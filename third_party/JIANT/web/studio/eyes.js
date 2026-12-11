// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant)
// JIANT EYES: a small world with physics, driven by the music, drawn as pixel art. Depth and weather with few means:
// a low resolution (320 x 180, scaled up without smoothing), a palette of four to six colours, flat silhouettes in
// layers (no volume: only position and layer), the far ones lighter in the fog, light and mist as ordered dither. An
// organic ball (a soft body: a ring of masses on springs) runs through it: each kick makes it jump, each snare drops
// circuit parts that it hits, the hats throw sparks, the levels are the wind in the grass and the trees. The palette
// still measures: the lighter, the faster (the ball, the parts) or the nearer to the light.
// Input: { levels[6] 0..1, hits (bit 0 kick, 1 snare, 2 hat, 3 other) } as Studio's visuals get it.
//   const e = new Eyes(W, H, seed); e.input(t); e.frame(now, { mix, def, react }); ctx.drawImage(e.out, 0, 0)
const LW = 320, LH = 180;
/* the palettes, dark to light (the scenes pick one by the seed) */
export const PALETTES = {
  forest: ["#0b140d", "#1d3b22", "#3f6e35", "#86b552", "#e4f3b2"],
  moss: ["#2a2830", "#3d4b5c", "#5e7a5c", "#a8ad7e", "#efecd2"],
  night: ["#0d1a1f", "#1d3436", "#4f6f62", "#c9e3b8"],
  bone: ["#000000", "#3b3b3b", "#7c7c7c", "#c9c9c9", "#ffffff"],
  ink: ["#000000", "#ffffff"],
  cyan: ["#081a44", "#163a86", "#4f7cc0", "#b6d2ee", "#f4f9ff"],          // cyanotype
  field: ["#0a0a07", "#2e2c18", "#7c6a30", "#d6bf62", "#fff6d2"],         // a microscope's dark field
  scan: ["#03070a", "#0c2a30", "#277470", "#86dcc4", "#effff8"],          // a laser scan
  byte: ["#000000", "#2a0a14", "#7a1424", "#e8361c", "#ff8a1a", "#ffd25a", "#fff1d0"],   // JIANT BYTE's screen: black, embers, orange, a white core
  bytev: ["#000000", "#140a2e", "#4a2a8a", "#a77bff", "#ff7a1a", "#ffe8c0"],             // with its violet
  ear: ["#08080a", "#1f3cff", "#ff3d2e", "#17b26a", "#ff8fd8", "#5cc8ff", "#ffd21a", "#f2ecdc"],   // JIANT EAR, overprint
  heat: ["#000000", "#1c0638", "#5a0f6e", "#a8205a", "#e0482c", "#f79a1e", "#ffe066", "#ffffff"],   // thermal: black to white through the iron glow
};
const SCENES = [...FLAT.map((n) => [n, "ear"]), ["fecho", "byte"], ["fecho", "heat"], ["fpoints", "scan"], ["fpoints", "bytev"], ["fcut", "bone"], ["fcut", "byte"], ["fslit", "heat"], ["fslit", "ink"], ["oballs", "ear"], ["oframes", "ear"], ["obars", "ear"], ["owaves", "ear"], ["oworm", "ear"], ["odiscs", "ear"], ["odots", "ear"], ["shud", "ear"], ["schroma", "ear"], ["sglyph", "ear"], ["ssprinkle", "ear"], ["sburst", "ear"], ["sdna", "heat"], ["sspectrum", "ear"], ["sconfetti", "ear"], ["sspeck", "ear"], ["sfield", "ear"], ["slife", "ear"], ["slifec", "ear"]];
export { SCENES };
import { OVERPRINT, drawOverprint } from "./overprint.js";
import { SPECIMEN, drawSpecimen } from "./specimen.js";
import { LIFE, drawLife } from "./life.js";
import { FLAT, drawFlat, flatName } from "./flat.js";
export { FLAT, flatName };
export { OVERPRINT };
export const FW_SCENES = ["fecho", "fpoints", "fcut", "fslit"];   // made of the firmware's own screen
const BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5].map((v) => v / 16 - 0.5);
const hex = (c) => [parseInt(c.slice(1, 3), 16), parseInt(c.slice(3, 5), 16), parseInt(c.slice(5, 7), 16)];
const rnd = (s) => () => ((s = (s * 16807) % 2147483647) / 2147483647);
/* the old export: a colour of the heat palette by v 0..1 */
export function heat(v, a = 1) { const P = PALETTES.heat.map(hex), i = Math.max(0, Math.min(P.length - 1, Math.round(v * (P.length - 1)))); return `rgba(${P[i][0]},${P[i][1]},${P[i][2]},${a})`; }
export class Eyes {
  constructor(W, H, seed = 7, pick = -1) {
    this.W = W; this.H = H; this.out = document.createElement("canvas"); this.out.width = W; this.out.height = H; this.og = this.out.getContext("2d");
    this.sm = document.createElement("canvas"); this.sm.width = LW; this.sm.height = LH; this.g = this.sm.getContext("2d", { willReadFrequently: true });
    const r = rnd(((Math.imul(seed || 7, 2654435761) >>> 0) % 2147483646) + 1); r(); r(); const sc = SCENES[pick >= 0 && pick < SCENES.length ? pick : Math.floor(r() * SCENES.length)];
    this.scene = sc[0]; this.palName = sc[1]; this.P = PALETTES[sc[1]]; this.PR = this.P.map(hex); this.r = r;
    this.lv = new Float32Array(6); this.wind = 0; this.camX = 0; this.t = 0; this.last = 0; this.flash = 0; this.objs = []; this.sparks = [];
    this.R = 5; this.N = 14; this.pts = []; this.light = 0.6;
    for (let i = 0; i < this.N; i++) { const a = i / this.N * Math.PI * 2, x = 60 + Math.cos(a) * this.R, y = 80 + Math.sin(a) * this.R; this.pts.push({ x, y, px: x, py: y }); }
    this.c = { x: 60, y: 80, px: 60, py: 80 };
    /* the layers, far (d small) to near: trees (a trunk, a crown of blobs) or, at night, pines; a stretch of ground */
    this.layers = [0.06, 0.12, 0.2, 0.3, 0.42, 0.56, 0.75].map((d) => ({ d, items: Array.from({ length: 14 }, (_, k) => ({ x: k * 34 / (0.4 + d) + r() * 30, h: (40 + r() * 50) * (0.55 + d * 0.7), w: 2 + d * 4 + r() * 2, lean: (r() - 0.5) * 0.25, seed: (r() * 1e9) | 0, ph: r() * 6 })) }));
    this.grass = Array.from({ length: 70 }, () => ({ x: r() * LW, h: 8 + r() * 22, ph: r() * 6, lean: 0.2 + r() * 0.5 }));
    this.stars = Array.from({ length: 50 }, () => ({ x: r() * LW, y: r() * LH * 0.55, b: r() }));
    this.moon = { x: 30 + r() * 60, y: 18 + r() * 20 };
    /* fireflies: points in depth (z 0.25 near .. 3 far), wandering, coming and going toward the eye; each one's glow on and
       off at its own pace, lit together by the music */
    this.flies = Array.from({ length: 46 }, () => ({ x: r() * LW * 2, y: LH * (0.15 + r() * 0.7), z: 0.3 + r() * 2.6, vx: (r() - 0.5) * 0.3, vy: (r() - 0.5) * 0.1, vz: (r() - 0.5) * 0.01, ph: r() * 6.28, rate: 0.4 + r() * 1.4, glow: 0 }));
  }
  ground(x) {
    if (["micro", "trails", "radar", "tunnel", "scope", "orbit", "fecho", "fpoints", "fcut", "fslit"].includes(this.scene)) return LH * 0.94;
    if (this.scene === "life") return LH * 0.9;
    if (this.scene === "block") return LH * 0.9;
    if (this.scene === "cloud") return LH * 0.82 + Math.sin(x * 0.01) * 3;
    if (this.scene === "corridor") return LH * 0.88;
    if (this.scene === "cave") return LH * 0.86 + Math.sin(x * 0.02) * 2;
    if (this.scene === "lines") return LH * 0.82 + Math.sin(x * 0.01) * 5;
    return this.scene === "night" ? LH * 0.86 - Math.sin(x * 0.006) * 22 - Math.sin(x * 0.017 + 2) * 5 : LH * 0.84 + Math.sin(x * 0.012) * 6 + Math.sin(x * 0.031 + 1.3) * 3; }
  input(t) {
    if (t.levels) for (let i = 0; i < 6; i++) this.lv[i] = Math.max(this.lv[i] * 0.6, t.levels[i] || 0);
    const h = t.hits | 0; if (!h) return;
    this.ohits = (this.ohits | 0) | h;
    const k = this.react ?? 0.6;
    if (h & 1) {                                                   // a kick: a jump (its speed set, not added: it never flies off)
      const f = (0.8 + 1.4 * (this.lv[0] || 0.6)) * (0.5 + k), onGround = this.c.y > this.ground(this.c.x) - this.R * 1.6, up = onGround ? f : f * 0.35;
      for (const p of [...this.pts, this.c]) { const vy = p.y - p.py; p.py = p.y - Math.min(vy, -up); p.px -= 0.25; }
      this.flash = 1;
    }
    if (h & 2) { this.dim = 1; if (Math.random() < 0.35 + (this.mixK ?? 0.5) * 0.4) this.spawn(1); }   // a snare: the lights falter, now and then a stone falls
    if (h & 4) for (let i = 0; i < 2; i++) this.sparks.push({ x: this.camX + Math.random() * LW, y: LH * (0.2 + Math.random() * 0.5), vx: (Math.random() - 0.5) * 0.15, vy: -0.03 - Math.random() * 0.05, life: 3 + Math.random() * 3 });   // a hat: a mote of dust
    if (h & 8) this.wind += 0.6;
    if (h & 1) for (const f of this.flies) if (f.z < 1.2 && Math.random() < 0.5) f.glow = 1;          // a kick lights the near ones
    if (h & 4) for (let i = 0; i < 4; i++) this.flies[(Math.random() * this.flies.length) | 0].glow = 1;   // a hat, a few anywhere
  }
  spawn(n) {
    for (let i = 0; i < n; i++) {
      const s = 2 + Math.random() * 3;
      this.objs.push({ kind: (Math.random() * 3) | 0, x: this.c.x + 30 + Math.random() * LW * 0.6, y: -10 - Math.random() * 40, vx: -0.3 - Math.random() * 0.6, vy: 0, a: Math.random() * 6, va: (Math.random() - 0.5) * 0.15, s, life: 9 });
    }
    if (this.objs.length > 30) this.objs.splice(0, this.objs.length - 30);
  }
  spring(a, b, L, k) { const dx = b.x - a.x, dy = b.y - a.y, d = Math.hypot(dx, dy) || 1, f = (d - L) / d * 0.5 * k; a.x += dx * f; a.y += dy * f; b.x -= dx * f; b.y -= dy * f; }
  step(dt) {
    const G = 0.12, soft = 0.35 + (1 - (this.def ?? 0.5)) * 0.6, drift = 0.12 + this.lv[1] * 0.25, all = [...this.pts, this.c];
    for (const p of all) { const vx = (p.x - p.px) * 0.995, vy = (p.y - p.py) * 0.995; p.px = p.x; p.py = p.y; p.x += vx + drift * 0.02; p.y += vy + G; }
    for (let it = 0; it < 4; it++) {
      for (let i = 0; i < this.N; i++) { const a = this.pts[i], b = this.pts[(i + 1) % this.N]; this.spring(a, b, 2 * this.R * Math.sin(Math.PI / this.N), soft); this.spring(a, this.c, this.R, soft * 0.5); }
      for (const p of all) {
        if (p.y < this.R) { p.y = this.R; p.py = Math.min(p.py, p.y); }   // (the sky's ceiling)
        const gy = this.ground(p.x); if (p.y > gy) { const vy = p.y - p.py; p.y = gy; p.py = gy + vy * 0.55; p.px = p.x - (p.x - p.px) * 0.9; }
      }
    }
    this.camX += (this.c.x - LW * 0.33 - this.camX) * 0.08;
    for (const o of this.objs) {
      o.vy += 0.14; o.x += o.vx; o.y += o.vy; o.a += o.va; o.life -= dt;
      const gy = this.ground(o.x) - o.s * 0.5; if (o.y > gy) { o.y = gy; o.vy *= -0.45; o.vx *= 0.9; o.va *= 0.9; }
      const dx = o.x - this.c.x, dy = o.y - this.c.y, d = Math.hypot(dx, dy), m = this.R + o.s * 0.6;
      if (d < m && d > 0.01) {
        const nx = dx / d, ny = dy / d; o.x += nx * (m - d); o.y += ny * (m - d); const vn = o.vx * nx + o.vy * ny; if (vn < 0) { o.vx -= 1.6 * vn * nx; o.vy -= 1.6 * vn * ny; }
        for (const p of this.pts) { const qx = p.x - o.x, qy = p.y - o.y, qd = Math.hypot(qx, qy); if (qd < o.s) { p.x += qx / (qd || 1) * (o.s - qd) * 0.5; p.y += qy / (qd || 1) * (o.s - qd) * 0.5; } }   // a dent
      }
    }
    this.objs = this.objs.filter((o) => o.life > 0 && o.x > this.camX - 60);
    for (const s of this.sparks) { s.x += s.vx + Math.sin(this.t + s.y) * 0.05; s.y += s.vy; s.life -= dt; }
    this.sparks = this.sparks.filter((s) => s.life > 0);
    this.wind = this.wind * 0.97 + this.lv[2] * 0.05; this.flash *= 0.9;
    for (const f of this.flies) {                                    // a slow wander; toward the eye and away again
      f.vx += (Math.random() - 0.5) * 0.02; f.vy += (Math.random() - 0.5) * 0.015; f.vz += (Math.random() - 0.5) * 0.0015;
      f.vx *= 0.98; f.vy *= 0.97; f.vz *= 0.99; f.x += f.vx; f.y += f.vy; f.z += f.vz;
      if (f.z < 0.25 || f.z > 3) f.vz = -f.vz * 0.8, f.z = Math.max(0.25, Math.min(3, f.z));
      if (f.y < LH * 0.1 || f.y > LH * 0.85) f.vy = -f.vy;
      const sx = (f.x - this.camX / f.z); if (sx < -40) f.x += LW + 80; else if (sx > LW + 40) f.x -= LW + 80;
      f.glow = Math.max(f.glow * 0.94, Math.max(0, Math.sin(this.t * f.rate + f.ph)) ** 6 * (0.5 + this.lv[1] * 0.6));
    }
    for (let i = 0; i < 6; i++) this.lv[i] *= 0.96;
    if (this.c.x > 1e6) { const d = this.c.x - 300; for (const p of all) { p.x -= d; p.px -= d; } this.camX -= d; for (const o of this.objs) o.x -= d; }
  }
  col(i) { const P = this.P; return P[Math.max(0, Math.min(P.length - 1, Math.round(i)))]; }
  /* a colour between palette steps (0..1, dark to light): the dither makes it out of the two around it */
  mix(v) { const P = this.PR, x = Math.max(0, Math.min(1, v)) * (P.length - 1), i = Math.floor(x), f = x - i, a = P[i], b = P[Math.min(P.length - 1, i + 1)]; return `rgb(${a[0] + (b[0] - a[0]) * f},${a[1] + (b[1] - a[1]) * f},${a[2] + (b[2] - a[2]) * f})`; }
  frame(now, K = {}) {
    this.def = K.def ?? 0.5; this.react = K.react ?? 0.6; this.mixK = K.mix ?? 0.5;
    const dt = Math.min(0.05, (now - (this.last || now)) / 1000) || 0.016; this.last = now; this.t += dt;
    if (OVERPRINT.includes(this.scene)) return drawOverprint(this, dt);
    if (SPECIMEN.includes(this.scene)) return drawSpecimen(this, dt);
    if (LIFE.includes(this.scene)) return drawLife(this, dt);
    if (FLAT.includes(this.scene)) return drawFlat(this, dt);
    this.step(dt);
    this.bob = Math.sin(this.t * 0.45) * 3 + Math.sin(this.t * 0.17) * 2;   // the eye breathing: near things move more
    const g = this.g, lvl = Math.max(...this.lv), night = this.scene === "night", n = this.P.length;
    if (["corridor", "cave", "lines", "cloud", "micro", "trails", "block", "radar", "tunnel", "life", "scope", "orbit", "fecho", "fpoints", "fcut", "fslit"].includes(this.scene)) this.backdrop(g, lvl, n); else {
    // the sky: the light behind the layers (lighter where it comes from), a little more with the music
    const sky = g.createLinearGradient(0, 0, 0, LH);
    if (night) { sky.addColorStop(0, this.mix(0)); sky.addColorStop(1, this.mix(0.04 + lvl * 0.08)); }
    else { sky.addColorStop(0, this.mix(0.55 + lvl * 0.2 + this.flash * 0.1)); sky.addColorStop(1, this.mix(0.35)); }
    g.fillStyle = sky; g.fillRect(0, 0, LW, LH);
    if (night) {                                                    // stars that twinkle with the highs, a moon with its craters
      for (const s of this.stars) if (s.b > 0.35 - this.lv[4] * 0.3) { g.fillStyle = this.col(n - 1 - (s.b < 0.6 ? 1 : 0)); g.fillRect(((s.x - this.camX * 0.02) % LW + LW) % LW | 0, s.y | 0, 1, 1); }
      g.fillStyle = this.col(n - 1); g.beginPath(); g.arc(this.moon.x, this.moon.y, 6, 0, Math.PI * 2); g.fill();
      g.fillStyle = this.col(n - 2); g.fillRect(this.moon.x - 2, this.moon.y - 2, 2, 2); g.fillRect(this.moon.x + 1, this.moon.y + 1, 2, 1);
    } else {                                                        // shafts of light through the canopy (dithered)
      g.globalAlpha = 0.25 + lvl * 0.25;
      for (let k = 0; k < 4; k++) { const x0 = ((k * 97 - this.camX * 0.1) % (LW + 80) + LW + 80) % (LW + 80) - 40; g.fillStyle = this.col(n - 1); g.beginPath(); g.moveTo(x0, 0); g.lineTo(x0 + 14, 0); g.lineTo(x0 + 46, LH); g.lineTo(x0 + 22, LH); g.fill(); }
      g.globalAlpha = 1;
    }
    // the layers, far to near: each one slower than the camera, lighter in the fog the farther it is
    for (const L of this.layers) {
      const off = this.camX * L.d, span = 14 * 34 / (0.4 + L.d), shade = night ? 0.18 + L.d * 0.5 : 0.18 + (1 - L.d) * 0.5;
      const bob = this.bob * L.d, base = (x) => this.ground(x + off) - 16 * (1 - L.d) - (night ? 30 * (1 - L.d) : 10 * (1 - L.d)) + bob;
      if (L.d < 0.1 && !L.ridge) L.ridge = true;                    // (the farthest: a mountain ridge, not trees)
      g.fillStyle = this.mix(shade);
      g.beginPath(); g.moveTo(0, LH); for (let x = 0; x <= LW; x += 4) g.lineTo(x, base(x)); g.lineTo(LW, LH); g.fill();
      if (L.ridge) { g.beginPath(); g.moveTo(0, LH); for (let x = 0; x <= LW; x += 3) { const wx = x + off; g.lineTo(x, base(x) - 26 - Math.abs(Math.sin(wx * 0.011)) * 30 - Math.abs(Math.sin(wx * 0.037 + 1)) * 10); } g.lineTo(LW, LH); g.fill(); continue; }
      for (const it of L.items) {
        const x = ((it.x - off) % span + span) % span - 20; if (x > LW + 20) continue;
        const y = base(x), sway = Math.sin(this.t * (1 + L.d) + it.ph) * (0.6 + this.wind * 4) * L.d;
        if (night) {                                                // a pine: stacked triangles, a thin trunk
          g.fillRect(x | 0, (y - it.h * 0.2) | 0, 1, (it.h * 0.2) | 0);
          for (let s = 0; s < 5; s++) { const yy = y - it.h * (0.15 + s * 0.17), w = (it.h * 0.22) * (1 - s * 0.16); g.beginPath(); g.moveTo(x - w + sway * s, yy); g.lineTo(x + w + sway * s, yy); g.lineTo(x + sway * (s + 1), yy - it.h * 0.24); g.fill(); }
        } else {                                                    // a tree: a leaning trunk, a crown of blobs, branches as lines
          const tx = x + it.lean * it.h + sway * 2; g.beginPath(); g.moveTo(x - it.w / 2, y + 2); g.lineTo(x + it.w / 2, y + 2); g.lineTo(tx + it.w * 0.3, y - it.h); g.lineTo(tx - it.w * 0.3, y - it.h); g.fill();
          const rr = rnd(it.seed); for (let b = 0; b < 6; b++) { g.beginPath(); g.arc(tx + (rr() - 0.5) * it.h * 0.6 + sway * 3, y - it.h - rr() * it.h * 0.35, it.h * (0.12 + rr() * 0.12), 0, Math.PI * 2); g.fill(); }
        }
      }
      // mist between this layer and the next: a band of the lighter colour (dithered by the quantizer)
      if (!night && L.d < 0.7) { const mg = g.createLinearGradient(0, LH * 0.45, 0, LH); mg.addColorStop(0, "rgba(0,0,0,0)"); mg.addColorStop(1, this.mix(night ? 0.3 : 0.7)); g.globalAlpha = 0.18; g.fillStyle = mg; g.fillRect(0, 0, LW, LH); g.globalAlpha = 1; }
    }
    // the ground the ball runs on: the darkest; at night a hill lit in hatches that run with the wind
    g.fillStyle = this.col(0); g.beginPath(); g.moveTo(0, LH); for (let x = 0; x <= LW; x += 2) g.lineTo(x, this.ground(x + this.camX)); g.lineTo(LW, LH); g.fill();
    if (night) {
      g.fillStyle = this.col(n - 1);
      for (let x = 0; x < LW; x += 2) g.fillRect(x, Math.round(this.ground(x + this.camX)), 2, 1);
      for (let row = 0; row < 14; row++) for (let x = -20; x < LW; x += 9) {
        const wx = x + ((row * 37 + Math.floor(this.camX * 1.1)) % 9), gy = this.ground(wx + this.camX) + 4 + row * 5; if (gy > LH) continue;
        const len = 3 + Math.abs((row * 7 + x) % 5) + Math.round(this.wind * 3); g.fillStyle = this.col(row % 3 ? n - 2 : n - 1); g.fillRect(Math.round(wx), Math.round(gy - Math.abs(Math.round(wx) % 3)), len, 1);
      }
    }
    }
    g.save(); g.translate(-Math.round(this.camX), 0);
    // stones that fall: dark, small, irregular
    for (const o of this.objs) {
      g.fillStyle = this.col(0); g.save(); g.translate(Math.round(o.x), Math.round(o.y)); g.rotate(Math.round(o.a * 4) / 4);
      g.beginPath(); g.moveTo(-o.s * 0.6, 0); g.lineTo(-o.s * 0.2, -o.s * 0.5); g.lineTo(o.s * 0.5, -o.s * 0.3); g.lineTo(o.s * 0.6, o.s * 0.3); g.lineTo(-o.s * 0.3, o.s * 0.5); g.fill(); g.restore();
    }
    // the ball: one flat shape, lighter the faster it goes (and on a kick); its eyes
    const pts = this.pts, cx = this.c.x, cy = this.c.y, sp = Math.min(1, Math.hypot(this.c.x - this.c.px, this.c.y - this.c.py) / 4);
    /* the being: in the dark a pale wisp with a halo that breathes, against the light a small dark shape with one pale
       point; never a face */
    const glow = ["night", "lines", "trails", "block", "radar", "tunnel", "life", "scope", "orbit", "fecho", "fpoints", "fcut", "fslit"].includes(this.scene), shape = () => { g.beginPath(); for (let i = 0; i <= this.N; i++) { const a = pts[i % this.N], b = pts[(i + 1) % this.N], mx = (a.x + b.x) / 2, my = (a.y + b.y) / 2; i ? g.quadraticCurveTo(a.x, a.y, mx, my) : g.moveTo(mx, my); } };
    if (this.scene === "cloud") {                                  // a cloud of points, like the scan around it
      for (let i = 0; i < 40; i++) { const a = Math.random() * 6.283, rr = Math.sqrt(Math.random()) * this.R; g.fillStyle = this.col(n - 1 - (i % 2)); g.fillRect(Math.round(cx + Math.cos(a) * rr), Math.round(cy + Math.sin(a) * rr), 1, 1); }
    } else if (this.scene === "micro") {                           // a cell: a bright rim, a darker grain inside, cilia beating
      shape(); g.fillStyle = this.col(1); g.fill(); g.strokeStyle = this.col(n - 1); g.lineWidth = 1; g.stroke();
      for (let i = 0; i < this.N; i++) { const p = pts[i], a = Math.atan2(p.y - cy, p.x - cx) + Math.sin(this.t * 9 + i) * 0.4; g.fillStyle = this.col(n - 2); g.fillRect(Math.round(p.x + Math.cos(a) * 2), Math.round(p.y + Math.sin(a) * 2), 1, 1); }
    } else if (glow) {
      const hr = this.R * (3 + this.flash * 2 + this.lv[0] * 2), hg = g.createRadialGradient(cx, cy, 1, cx, cy, hr); hg.addColorStop(0, this.mix(0.85)); hg.addColorStop(1, "rgba(0,0,0,0)");
      g.globalAlpha = 0.5; g.fillStyle = hg; g.fillRect(cx - hr, cy - hr, hr * 2, hr * 2); g.globalAlpha = 1;
      shape(); g.fillStyle = this.col(n - 1); g.fill();
    } else {
      shape(); g.fillStyle = this.col(0); g.fill();
      const vx = this.c.x - this.c.px; g.fillStyle = this.col(n - 1); g.fillRect(Math.round(cx + Math.sign(vx) * 2), Math.round(cy - 1), 1, 1);
    }
    for (const s of this.sparks) { g.globalAlpha = Math.min(1, s.life) * 0.8; g.fillStyle = this.col(n - 1); g.fillRect(Math.round(s.x), Math.round(s.y), 1, 1); }
    g.globalAlpha = 1;
    g.restore();
    // by day the canopy above: a dark ceiling with a ragged edge and hanging vines, two near trunks framing the view
    if (this.scene === "forest") {
      g.fillStyle = this.col(0); g.beginPath(); g.moveTo(0, 0);
      for (let x = 0; x <= LW; x += 4) { const wx = x + this.camX * 1.2; g.lineTo(x, 10 + Math.sin(wx * 0.05) * 6 + Math.sin(wx * 0.13) * 4 + (Math.sin(wx * 0.7) > 0.6 ? 6 : 0)); }
      g.lineTo(LW, 0); g.fill();
      for (let k = 0; k < 9; k++) { const x = ((k * 41 - this.camX * 1.2) % (LW + 40) + LW + 40) % (LW + 40) - 20, len = 10 + ((k * 13) % 22), sw = Math.sin(this.t * 1.5 + k) * (1 + this.wind * 4); for (let j = 0; j < len; j++) g.fillRect(Math.round(x + sw * j / len), 12 + j, 1, 1); }
      for (let k = 0; k < 2; k++) { const x = ((k * 230 + 60 - this.camX * 1.6) % (LW + 160) + LW + 160) % (LW + 160) - 80; g.beginPath(); g.moveTo(x, 0); g.lineTo(x + 16, 0); g.lineTo(x + 22, LH); g.lineTo(x - 4, LH); g.fill(); }
    }
    // the nearest: dark fronds at the bottom corners, faster than everything (the eye is among them)
    if (this.scene === "forest" || night || this.scene === "cave") {
      g.fillStyle = this.col(0);
      for (let k = 0; k < 3; k++) {
        const x0 = ((k * 170 + 40 - this.camX * 2.2) % (LW + 200) + LW + 200) % (LW + 200) - 100, y0 = LH + 6 - this.bob * 1.6, sw = Math.sin(this.t * 0.9 + k) * (2 + this.wind * 8);
        for (let f = 0; f < 7; f++) { const a = -Math.PI / 2 + (f - 3) * 0.32 + sw * 0.02, L2 = 40 + (f % 3) * 16; g.beginPath(); g.moveTo(x0, y0); g.quadraticCurveTo(x0 + Math.cos(a) * L2 * 0.6 + sw, y0 + Math.sin(a) * L2 * 0.6, x0 + Math.cos(a + 0.3) * L2 + sw * 1.5, y0 + Math.sin(a + 0.3) * L2); g.lineTo(x0 + Math.cos(a + 0.36) * L2 * 0.9 + sw * 1.4, y0 + Math.sin(a + 0.36) * L2 * 0.9); g.quadraticCurveTo(x0 + Math.cos(a + 0.1) * L2 * 0.5, y0 + Math.sin(a + 0.1) * L2 * 0.5, x0 + 3, y0); g.fill(); }
      }
    }
    // the grass in front: blades swaying with the wind, their tips lit on a hit
    if (this.scene === "forest" || night || this.scene === "cave") for (const b of this.grass) {
      const x0 = ((b.x - this.camX * 1.3) % (LW + 20) + LW + 20) % (LW + 20) - 10, sw = Math.sin(this.t * 2 + b.ph) * (1 + this.wind * 6) + b.lean * 8;
      for (let j = 0; j < b.h; j++) { const f = j / b.h, x = Math.round(x0 + sw * f * f), y = LH - j; g.fillStyle = j > b.h - 3 && this.flash > 0.3 ? this.col(n - 1) : this.col(f > 0.6 ? 2 : 1); g.fillRect(x, y, 1, 1); }
    }
    // the atmosphere: fog drifting in slow bands, the light breathing with the low end (failing for a moment on a snare),
    // the edges sinking into the dark
    this.dim = (this.dim || 0) * 0.9; this.light += ((0.55 + this.lv[0] * 0.35) - this.light) * 0.05;
    for (let b = 0; b < 3; b++) { const y = LH * (0.35 + b * 0.17) + Math.sin(this.t * 0.2 + b * 2) * 8; const fg = g.createLinearGradient(0, y - 14, 0, y + 14); fg.addColorStop(0, "rgba(0,0,0,0)"); fg.addColorStop(0.5, this.mix(0.6)); fg.addColorStop(1, "rgba(0,0,0,0)"); g.globalAlpha = 0.12 + this.lv[2] * 0.1; g.fillStyle = fg; g.fillRect(0, y - 14, LW, 28); }
    g.globalAlpha = Math.max(0, Math.min(0.85, (1 - this.light) * 0.9 + this.dim * 0.5)); g.fillStyle = this.col(0); g.fillRect(0, 0, LW, LH);
    const vg = g.createRadialGradient(LW / 2, LH * 0.55, LH * 0.35, LW / 2, LH * 0.55, LW * 0.62); vg.addColorStop(0, "rgba(0,0,0,0)"); vg.addColorStop(1, this.col(0)); g.globalAlpha = 0.85; g.fillStyle = vg; g.fillRect(0, 0, LW, LH);
    g.globalAlpha = 1;
    // the fireflies, far to near: the nearer the bigger and brighter (and blurred into a halo); their glow in the
    // palette's heat, black to white; drawn over the dark, as light is
    for (const f of [...this.flies].sort((a, b) => b.z - a.z)) {
      if (f.glow < 0.05) continue;
      const sx = f.x - this.camX / f.z, sy = LH * 0.5 + (f.y - LH * 0.5) / Math.max(0.6, f.z * 0.8), k = f.glow / f.z, hr = 1.5 + 5 / f.z;
      if (sx < -10 || sx > LW + 10) continue;
      const hg = g.createRadialGradient(sx, sy, 0, sx, sy, hr); hg.addColorStop(0, this.mix(Math.min(1, 0.45 + k * 0.6))); hg.addColorStop(1, "rgba(0,0,0,0)");
      g.globalAlpha = Math.min(1, 0.25 + k * 0.6); g.fillStyle = hg; g.fillRect(sx - hr, sy - hr, hr * 2, hr * 2);
      g.globalAlpha = 1; g.fillStyle = this.mix(Math.min(1, 0.6 + k * 0.5)); const d = f.z < 0.6 ? 2 : 1; g.fillRect(Math.round(sx), Math.round(sy), d, d);
    }
    this.quantize();
    this.og.imageSmoothingEnabled = false; this.og.drawImage(this.sm, 0, 0, this.W, this.H);
  }
  /* the scenes in perspective or in line: a corridor of doors and ceiling lamps going on and on; a cave of arches
     toward the light at its end; a terrain of ridge lines that the music lifts. The camera walks: their depth cycles */
  backdrop(g, lvl, n) {
    const t = this.t, walk = (this.camX * 0.02) % 1, M = 15;
    if (this.scene === "cloud") return this.drawCloud(g, lvl, n);
    if (this.scene === "micro") return this.drawMicro(g, lvl, n);
    if (this.scene === "trails") return this.drawTrails(g, lvl, n);
    if (this.scene === "block") return this.drawBlock(g, lvl, n);
    if (this.scene === "radar") return this.drawRadar(g, lvl, n);
    if (this.scene === "tunnel") return this.drawTunnel(g, lvl, n);
    if (this.scene === "life") return this.drawLife(g, lvl, n);
    if (this.scene === "scope") return this.drawScope(g, lvl, n);
    if (this.scene === "orbit") return this.drawOrbit(g, lvl, n);
    if (FW_SCENES.includes(this.scene)) return this.drawFw(g, lvl, n);
    if (this.scene === "lines") {                                    // ridges back to front, each hiding what is behind it
      g.fillStyle = this.col(0); g.fillRect(0, 0, LW, LH);
      g.strokeStyle = this.col(n - 1); g.lineWidth = 1;
      for (let gx = 0; gx < 4; gx++) for (let gy = 0; gy < 3; gy++) g.strokeRect(16 + gx * 22 + 0.5, 12 + gy * 22 + 0.5, 22, 22);   // a map's grid
      const r = rnd(this.mapSeed || (this.mapSeed = 99));
      for (let i = 0; i < 18; i++) {
        const y0 = LH * 0.22 + i * 6.5, amp = (4 + i * 0.6) * (0.5 + lvl * 1.6), z = i / 18;
        g.beginPath(); g.moveTo(-2, LH);
        const pts = []; for (let x = -2; x <= LW + 2; x += 3) { const wx = x + this.camX * (0.3 + z); const c = Math.exp(-((x - LW * 0.55) ** 2) / (2 * (LW * 0.22) ** 2)); pts.push([x, y0 - c * amp * (Math.sin(wx * 0.05 + i) * 0.6 + Math.sin(wx * 0.013 + i * 1.7) + 1.2) - Math.abs(Math.sin(wx * 0.31 + i)) * c * 2]); }
        for (const [x, y] of pts) g.lineTo(x, y); g.lineTo(LW + 2, LH); g.fillStyle = this.col(0); g.fill();
        g.strokeStyle = this.col(z > 0.6 ? n - 1 : Math.max(1, n - 2)); g.beginPath(); pts.forEach(([x, y], k) => (k ? g.lineTo(x, y + 0.5) : g.moveTo(x, y + 0.5))); g.stroke();
      }
      g.strokeStyle = this.col(n - 1); g.beginPath(); for (let x = 0; x <= LW; x += 2) { const y = this.ground(x + this.camX); x ? g.lineTo(x, y + 0.5) : g.moveTo(x, y + 0.5); } g.stroke();
      return;
    }
    const vx = LW / 2 + Math.sin(t * 0.3) * 6, vy = LH * (this.scene === "cave" ? 0.5 : 0.44), cave = this.scene === "cave", r = rnd(this.caveSeed || (this.caveSeed = 1234));
    const jag = this.jag || (this.jag = Array.from({ length: M + 2 }, () => Array.from({ length: 8 }, () => r())));
    const rect = (z) => { const s = 1 / (1 + z * 0.42); return { s, x0: vx - LW * 0.7 * s, x1: vx + LW * 0.7 * s, y0: vy - LH * 0.75 * s, y1: vy + LH * 0.62 * s }; };
    for (let k = 0; k < M; k++) {                                   // near (large) to far (small), each drawn over the one before
      const z = k - walk, R = rect(Math.max(0, z)), Rn = rect(Math.max(0, z + 1)), f = k / M;
      const tone = cave ? 0.05 + f * 0.95 * (0.8 + lvl * 0.3) : 0.75 * (1 - f) * (k % 2 ? 0.85 : 1) + 0.05;
      g.fillStyle = this.mix(tone);
      if (cave) {                                                   // a ragged arch
        const J = jag[(((k + Math.floor(this.camX * 0.02)) % (M + 2)) + M + 2) % (M + 2)], w = R.x1 - R.x0, h = R.y1 - R.y0;
        g.beginPath(); g.moveTo(R.x0 + J[0] * w * 0.08, R.y1);
        g.lineTo(R.x0 + J[1] * w * 0.06, R.y0 + h * 0.4); g.lineTo(R.x0 + w * (0.12 + J[2] * 0.08), R.y0 + J[3] * h * 0.08);
        g.lineTo(R.x1 - w * (0.12 + J[4] * 0.08), R.y0 + J[5] * h * 0.08); g.lineTo(R.x1 - J[6] * w * 0.06, R.y0 + h * 0.4); g.lineTo(R.x1 - J[7] * w * 0.08, R.y1); g.fill();
        g.fillStyle = this.mix(Math.max(0, tone - 0.15));             // stalactites from its top
        for (let q = 0; q < 5; q++) { const sx = R.x0 + w * (0.2 + q * 0.15 + J[q] * 0.05), sh = h * (0.05 + J[(q + 3) % 8] * 0.1); g.beginPath(); g.moveTo(sx - w * 0.02, R.y0 + h * 0.06); g.lineTo(sx + w * 0.02, R.y0 + h * 0.06); g.lineTo(sx, R.y0 + h * 0.06 + sh); g.fill(); }
      } else {
        g.fillRect(R.x0, R.y0, R.x1 - R.x0, R.y1 - R.y0);
        g.fillStyle = this.mix(Math.min(1, tone + 0.2));            // a door on each wall, a lamp on the ceiling
        const dw = (R.x0 - Rn.x0) * -0.5, dh = (R.y1 - R.y0) * 0.45;
        if (Math.abs(dw) > 1) { g.fillRect(R.x0 + (Rn.x0 - R.x0) * 0.3, R.y1 - dh - (R.y1 - Rn.y1) * 0.4, Math.max(1, (Rn.x0 - R.x0) * 0.35), dh); g.fillRect(R.x1 - (R.x1 - Rn.x1) * 0.65, R.y1 - dh - (R.y1 - Rn.y1) * 0.4, Math.max(1, (R.x1 - Rn.x1) * 0.35), dh); }
        const kk = k + Math.floor(this.camX * 0.02), dead = (kk * 7) % 5 === 0 || ((kk * 13) % 4 === 0 && (this.dim || 0) > 0.3) || Math.random() < 0.02;   // some lamps out, some failing
        g.fillStyle = dead ? this.mix(tone * 0.5) : this.col(n - 1); const lx = vx, ly = R.y0 + (Rn.y0 - R.y0) * 0.5, lw = (R.x1 - R.x0) * 0.03 * (0.7 + this.flash * 0.4);
        g.beginPath(); g.moveTo(lx - lw, ly); g.lineTo(lx, ly - lw * 0.4); g.lineTo(lx + lw, ly); g.lineTo(lx, ly + lw * 0.4); g.fill();
        g.strokeStyle = this.mix(tone * 0.6); g.lineWidth = 1;          // the carpet's stripes toward the vanishing point
        for (let q = -3; q <= 3; q++) { g.beginPath(); g.moveTo(vx + q * (R.x1 - R.x0) * 0.09, R.y1); g.lineTo(vx + q * (Rn.x1 - Rn.x0) * 0.09, Rn.y1); g.stroke(); }
      }
    }
    g.fillStyle = cave ? this.col(n - 1) : this.col(0); const E = rect(M); g.fillRect(E.x0, E.y0, E.x1 - E.x0, E.y1 - E.y0);   // the end: light, or dark
    g.fillStyle = this.col(0); g.fillRect(0, this.ground(0) + 1, LW, LH);                  // the floor the ball runs on
  }
  /* a laser scan: the world only as points, sampled from shapes (huts, a crane, trees, the ground's plane), denser near,
     colder far; the points shiver with the highs, the scan sweeps on each kick */
  drawCloud(g, lvl, n) {
    g.fillStyle = this.col(0); g.fillRect(0, 0, LW, LH);
    const r = rnd(4242 + Math.floor(this.camX / 400)), H0 = LH * 0.62;
    if (!this.cloudPts || this.cloudKey !== Math.floor(this.camX / 400)) {
      this.cloudKey = Math.floor(this.camX / 400); const P = [];
      for (let k = 0; k < 9; k++) {                                 // shapes along the way: boxes (huts), poles, crowns
        const x0 = k * 60 + r() * 30, z = 0.4 + r() * 1.6, w = 10 + r() * 30, h = 10 + r() * 40, kind = r();
        for (let i = 0; i < 260; i++) {
          let x, y;
          if (kind < 0.45) { x = x0 + r() * w; y = -r() * h; if (r() < 0.5) x = r() < 0.5 ? x0 : x0 + w; }               // a box's faces and edges
          else if (kind < 0.7) { x = x0 + w * 0.5 + (r() - 0.5) * 2; y = -r() * h * 1.6; if (r() < 0.3) { x = x0 + w * 0.5 + r() * w; y = -h * 1.4 - (x - x0 - w * 0.5) * 0.3; } }   // a pole, an arm (a crane)
          else { const a = r() * 6.283, rr = Math.sqrt(r()); x = x0 + w * 0.5 + Math.cos(a) * rr * w * 0.6; y = -h * 0.8 + Math.sin(a) * rr * h * 0.5; }   // a crown
          P.push({ x, y, z });
        }
      }
      for (let i = 0; i < 900; i++) P.push({ x: r() * 600, y: 0, z: 0.25 + r() * 2.5, ground: true });   // the ground's plane
      this.cloudPts = P;
    }
    const sweep = (this.t * 60 + this.flash * 120) % (LW + 60) - 30;
    for (const p of this.cloudPts) {
      const sx = ((p.x - this.camX * 0.5 / p.z) % 600 + 600) % 600 - 140, sy = H0 + (p.ground ? (1 / p.z) * 34 - 6 : p.y / p.z), j = (Math.random() - 0.5) * this.lv[4] * 2;
      if (sx < 0 || sx > LW || sy < 0 || sy > LH) continue;
      const near = Math.max(0, Math.min(1, 1 / p.z - 0.3)), lit = Math.abs(sx - sweep) < 10 ? 0.35 : 0;
      if (Math.random() > 0.55 + near * 0.45) continue;               // sparser far
      g.fillStyle = this.mix(Math.min(1, 0.2 + near * 0.6 + lit + lvl * 0.1)); const ps = p.z < 0.55 ? 2 : 1; g.fillRect(Math.round(sx + j), Math.round(sy + this.bob * near), ps, ps);
    }
    const hz = g.createLinearGradient(0, H0 - 40, 0, H0 + 10); hz.addColorStop(0, "rgba(0,0,0,0)"); hz.addColorStop(1, this.mix(0.25)); g.globalAlpha = 0.25; g.fillStyle = hz; g.fillRect(0, H0 - 40, LW, 50); g.globalAlpha = 1;
  }
  /* dark field: cells with bright rims and beating cilia drifting in a fluid, specks and bubbles with halos, the focus
     breathing with the low end */
  drawMicro(g, lvl, n) {
    g.fillStyle = this.col(0); g.fillRect(0, 0, LW, LH);
    const bg = g.createRadialGradient(LW * 0.5, LH * 0.5, 10, LW * 0.5, LH * 0.5, LW * 0.6); bg.addColorStop(0, this.mix(0.22 + lvl * 0.1)); bg.addColorStop(1, this.mix(0.02)); g.fillStyle = bg; g.fillRect(0, 0, LW, LH);
    if (!this.cells) { const r = rnd(777); this.cells = Array.from({ length: 12 }, () => ({ x: r() * LW, y: r() * LH, z: 0.45 + r() * 1.6, a: r() * 6.28, L: 24 + r() * 26, W: 8 + r() * 6, va: (r() - 0.5) * 0.004, v: 0.05 + r() * 0.12, ph: r() * 6 })).sort((a, b) => b.z - a.z); this.specks = Array.from({ length: 60 }, () => ({ x: r() * LW, y: r() * LH, s: r() < 0.2 ? 3 : 1, ph: r() * 6 })); }
    for (const p of this.specks) { const x = ((p.x - this.camX * 0.15 + Math.sin(this.t * 0.3 + p.ph) * 3) % LW + LW) % LW, y = p.y + Math.cos(this.t * 0.25 + p.ph) * 2;
      if (p.s > 1) { g.strokeStyle = this.col(n - 1); g.beginPath(); g.ellipse(x, y, 3, 2, 0, 0, Math.PI * 2); g.stroke(); g.fillStyle = this.col(n - 2); g.fillRect(Math.round(x) - 1, Math.round(y), 2, 1); }
      else { g.fillStyle = this.col(2); g.fillRect(Math.round(x), Math.round(y), 1, 1); } }
    for (const c of this.cells) {
      c.a += c.va + this.lv[1] * 0.002; c.x += Math.cos(c.a) * c.v; c.y += Math.sin(c.a) * c.v;
      const sc = 1 / c.z, far = c.z > 1.2, W2 = LW + 160 * sc, x = ((c.x - this.camX * 0.2 * sc) % W2 + W2) % W2 - 80 * sc, y = ((c.y % LH) + LH) % LH + this.bob * sc, pulse = (1 + Math.sin(this.t * 2 + c.ph) * 0.03 + this.lv[0] * 0.05) * sc;
      g.save(); g.translate(x, y); g.rotate(c.a); g.globalAlpha = far ? 0.45 : 1;
      if (far) { g.strokeStyle = this.mix(0.4); g.lineWidth = 1; g.beginPath(); g.ellipse(0, 0, c.L * pulse, c.W * pulse, 0, 0, Math.PI * 2); g.stroke(); g.restore(); g.globalAlpha = 1; continue; }   // out of focus: a faint rim
      g.fillStyle = this.mix(0.3); g.beginPath(); g.ellipse(0, 0, c.L * pulse, c.W * pulse, 0, 0, Math.PI * 2); g.fill();
      const r = rnd(Math.floor(c.ph * 1000)); g.fillStyle = this.mix(0.45); for (let i = 0; i < 40; i++) { const u = (r() - 0.5) * 1.8, v = (r() - 0.5) * 1.6; if (u * u + v * v < 0.8) g.fillRect(u * c.L, v * c.W, 1, 1); }   // its grain
      g.strokeStyle = this.col(n - 1); g.lineWidth = 1; g.beginPath(); g.ellipse(0, 0, c.L * pulse, c.W * pulse, 0, 0, Math.PI * 2); g.stroke();
      g.strokeStyle = this.col(n - 2); for (let i = 0; i < 28; i++) { const a = i / 28 * 6.283, ex = Math.cos(a) * c.L * pulse, ey = Math.sin(a) * c.W * pulse, b = a + Math.sin(this.t * 10 + i * 0.7) * 0.5; g.beginPath(); g.moveTo(ex, ey); g.lineTo(ex + Math.cos(b) * 3, ey + Math.sin(b) * 3); g.stroke(); }   // cilia
      g.restore();
    }
  }
  /* long exposure: lights that move with the music leave their trails; the picture fades slowly; the light heats with speed */
  drawTrails(g, lvl, n) {
    if (!this.acc) { this.acc = document.createElement("canvas"); this.acc.width = LW; this.acc.height = LH; this.ag = this.acc.getContext("2d"); this.ag.fillStyle = this.col(0); this.ag.fillRect(0, 0, LW, LH);
      const r = rnd(31); this.lights = Array.from({ length: 9 }, (_, i) => ({ x: r() * LW, y: r() * LH, px: 0, py: 0, f1: 0.3 + r(), f2: 0.2 + r(), ph: r() * 6, band: i % 3, z: 0.5 + r() * 2 })); }
    const a = this.ag; a.globalAlpha = 0.06 + (1 - lvl) * 0.04; a.fillStyle = this.col(0); a.fillRect(0, 0, LW, LH); a.globalAlpha = 1;
    for (const L of this.lights) {
      L.px = L.x; L.py = L.y; const e = this.lv[L.band * 2] || 0, sp = 0.6 + e * 3 + this.flash * 2;
      const zs = 1 / L.z;                                           // its distance: the nearer, the wider its path and its line
      L.x = LW * 0.5 + (Math.sin(this.t * L.f1 * sp * 0.6 + L.ph) * LW * 0.42 + Math.sin(this.t * 3.1 + L.ph) * e * 20) * Math.min(1.4, zs);
      L.y = LH * 0.5 + (Math.sin(this.t * L.f2 * sp * 0.7 + L.ph * 2) * LH * 0.4 + Math.cos(this.t * 2.3 + L.ph) * e * 14) * Math.min(1.4, zs) + this.bob * zs;
      if (!L.px && !L.py) continue;
      const v = Math.min(1, Math.hypot(L.x - L.px, L.y - L.py) / 6);
      a.strokeStyle = this.mix(Math.min(1, (0.3 + v * 0.5) * Math.min(1.3, 1 / L.z) + 0.1)); a.lineWidth = Math.max(1, (1 + e * 2) / L.z); a.lineCap = "round"; a.beginPath(); a.moveTo(L.px, L.py); a.lineTo(L.x, L.y); a.stroke();
      a.strokeStyle = this.mix(0.35); a.lineWidth = 1; a.setLineDash([1, 2]); a.beginPath(); a.moveTo(L.px + 3, L.py + 2); a.lineTo(L.x + 3, L.y + 2); a.stroke(); a.setLineDash([]);   // a dotted echo
    }
    g.drawImage(this.acc, 0, 0);
  }
  /* an isometric block of terrain in line, turning slowly: its surface ridges lifted by the music, its sides cut sheer */
  drawBlock(g, lvl, n) {
    g.fillStyle = this.col(0); g.fillRect(0, 0, LW, LH);
    for (let r2 = 1; r2 < 12; r2++) {                               // a floor of dots receding to the horizon
      const z = r2 * r2 * 0.6 + 4, y = LH * 0.62 + 260 / z + this.bob * 0.3; if (y > LH) continue;
      g.fillStyle = this.mix(Math.min(0.6, 0.12 + 3 / z)); for (let x = (this.t * 4 / z) % (40 / z * 4); x < LW; x += 160 / z + 2) g.fillRect(Math.round(x), Math.round(y), 1, 1);
    }
    const S = 24, half = S / 2, cx = LW * 0.5, cy = LH * 0.5 + this.bob * 0.6, rot = this.t * 0.08 + 0.6, cs = Math.cos(rot), sn = Math.sin(rot), k = 4.2, hgt = 38;
    const rotd = (u, v) => [u * cs - v * sn, u * sn + v * cs];
    const P = (u, v, h) => { const [x, y] = rotd(u, v); return [cx + (x - y) * k, cy + (x + y) * k * 0.5 - h]; };
    const H = (u, v) => { const q = this.t * 0.2; return (Math.sin(u * 0.45 + q) * 0.6 + Math.sin(v * 0.6 - q * 0.7) * 0.5 + Math.sin((u + v) * 1.3) * 0.25 + Math.sin(u * 2.9 + v * 2.1) * 0.15) * (5 + lvl * 12) + 8; };
    const C = [[-half, -half], [half, -half], [half, half], [-half, half]];
    const edges = [0, 1, 2, 3].map((i) => [C[i], C[(i + 1) % 4]]);
    const depth = ([[u0, v0], [u1, v1]]) => { const [x0, y0] = rotd(u0, v0), [x1, y1] = rotd(u1, v1); return x0 + y0 + x1 + y1; };
    const front = edges.slice().sort((a, b) => depth(b) - depth(a)).slice(0, 2);
    const line = (f, steps = 48) => { g.beginPath(); for (let i = 0; i <= steps; i++) { const [x, y] = f(i / steps); i ? g.lineTo(x, y) : g.moveTo(x, y); } g.stroke(); };
    g.lineWidth = 1;
    for (let j = -half; j <= half + 0.01; j += 1.5) {               // the surface: ridge lines across it, brighter where steep
      let prev = null;
      for (let i = -half; i <= half + 0.01; i += 0.75) {
        const p = P(i, j, H(i, j));
        if (prev) { const dh = Math.abs(p[1] - prev[1]); if (Math.random() > 0.05) { g.strokeStyle = this.mix(0.35 + Math.min(0.6, dh * 0.25) + lvl * 0.1); g.beginPath(); g.moveTo(prev[0], prev[1]); g.lineTo(p[0], p[1]); g.stroke(); } }
        prev = p;
      }
    }
    g.strokeStyle = this.col(n - 1);
    for (const [[u0, v0], [u1, v1]] of edges) line((t2) => P(u0 + (u1 - u0) * t2, v0 + (v1 - v0) * t2, H(u0 + (u1 - u0) * t2, v0 + (v1 - v0) * t2)));   // the surface's rim
    for (const [[u0, v0], [u1, v1]] of front) {                       // the two near sides: sheer, a ragged foot
      line((t2) => P(u0 + (u1 - u0) * t2, v0 + (v1 - v0) * t2, -hgt + Math.sin((u0 + (u1 - u0) * t2) * 3 + (v0 + (v1 - v0) * t2) * 2) * 1.5));
      for (const [u, v] of [[u0, v0], [u1, v1]]) { const [x, y] = P(u, v, H(u, v)), [x2, y2] = P(u, v, -hgt); g.beginPath(); g.moveTo(x, y); g.lineTo(x2, y2); g.stroke(); }
    }
  }
  /* ---- JIANT BYTE's own screens, in depth: RADAR, TUNNEL, LIFE, the formula SCOPE and ORBIT, in its embers palette */
  hud(g, n) {                                                       // the frame BYTE draws: corner brackets, a header line, ticks
    g.fillStyle = this.col(n - 3);
    for (const [x, y, dx, dy] of [[4, 4, 1, 1], [LW - 5, 4, -1, 1], [4, LH - 5, 1, -1], [LW - 5, LH - 5, -1, -1]]) { g.fillRect(x, y, 10 * dx || 1, 1); g.fillRect(x, y, 1, 10 * dy || 1); if (dx < 0) g.fillRect(x - 9, y, 10, 1); if (dy < 0) g.fillRect(x, y - 9, 1, 10); }
    for (let x = 20; x < LW - 20; x += 8) g.fillRect(x, 8, 1, x % 32 === 20 ? 3 : 1);
    const lv = this.lv; for (let i = 0; i < 6; i++) { g.fillStyle = this.col(Math.min(n - 1, 2 + Math.round(lv[i] * (n - 3)))); g.fillRect(LW - 46 + i * 6, LH - 10 - Math.round(lv[i] * 14), 4, Math.max(1, Math.round(lv[i] * 14))); }   // the six tracks' levels
  }
  drawRadar(g, lvl, n) {                                             // a radar seen from low: its rings an ellipse in perspective, the sweep, blips on the hits
    g.fillStyle = this.col(0); g.fillRect(0, 0, LW, LH);
    const cx = LW / 2, cy = LH * 0.58 + this.bob * 0.4, ang = this.t * (0.9 + lvl * 1.5);
    this.blips = (this.blips || []).filter((b) => (b.life -= 0.01) > 0); if (this.flash > 0.95 || Math.random() < this.lv[3] * 0.05) this.blips.push({ a: ang, r: 0.2 + Math.random() * 0.8, life: 1 });
    for (let k = 1; k <= 7; k++) { const R = k / 7; g.strokeStyle = this.mix(0.15 + R * 0.25); g.lineWidth = 1; g.beginPath(); g.ellipse(cx, cy, R * LW * 0.46, R * LH * 0.24, 0, 0, Math.PI * 2); g.stroke(); }
    for (let k = 0; k < 12; k++) { const a = k / 12 * 6.283; g.strokeStyle = this.mix(0.15); g.beginPath(); g.moveTo(cx, cy); g.lineTo(cx + Math.cos(a) * LW * 0.46, cy + Math.sin(a) * LH * 0.24); g.stroke(); }
    for (let w = 0; w < 26; w++) { const a = ang - w * 0.03; g.strokeStyle = this.mix(Math.max(0, 0.85 - w * 0.03)); g.beginPath(); g.moveTo(cx, cy); g.lineTo(cx + Math.cos(a) * LW * 0.46, cy + Math.sin(a) * LH * 0.24); g.stroke(); }   // the sweep and its afterglow
    for (const b of this.blips) { const x = cx + Math.cos(b.a) * b.r * LW * 0.46, y = cy + Math.sin(b.a) * b.r * LH * 0.24, h = (1 - b.r) * 24 + 4; g.fillStyle = this.mix(0.4 + b.life * 0.6); g.fillRect(Math.round(x), Math.round(y - h * b.life), 1, Math.round(h * b.life)); g.fillRect(Math.round(x) - 1, Math.round(y), 3, 1); }   // a blip rises off the plane
    this.hud(g, n);
  }
  drawTunnel(g, lvl, n) {                                            // BYTE's tunnel: rings rushing at the eye, turning with the levels, the near ones hot
    g.fillStyle = this.col(0); g.fillRect(0, 0, LW, LH);
    const cx = LW / 2 + Math.sin(this.t * 0.5) * 18, cy = LH / 2 + Math.cos(this.t * 0.37) * 10 + this.bob, spd = 0.25 + lvl * 0.9 + this.flash * 0.6;
    this.tz = ((this.tz || 0) + spd * 0.016) % 1;
    for (let k = 24; k >= 1; k--) {
      const z = k - this.tz * 1, s = 1 / (z * 0.18 + 0.05), sides = 6 + (k % 3 === 0 ? 2 : 0), rot = this.t * 0.3 + k * 0.08 * (1 + this.lv[1]);
      const R = Math.min(LW, 18 * s), heat2 = Math.min(1, 0.08 + 1.6 / z);
      g.strokeStyle = this.mix(heat2); g.lineWidth = z < 3 ? 2 : 1; g.beginPath();
      for (let i = 0; i <= sides; i++) { const a = rot + i / sides * 6.283; const x = cx + Math.cos(a) * R * 1.4, y = cy + Math.sin(a) * R; i ? g.lineTo(x, y) : g.moveTo(x, y); }
      g.stroke();
      if (k % 2 === 0) for (let i = 0; i < sides; i++) { const a = rot + i / sides * 6.283; g.fillStyle = this.mix(Math.min(1, heat2 + 0.2)); g.fillRect(Math.round(cx + Math.cos(a) * R * 1.4), Math.round(cy + Math.sin(a) * R), 1, 1); }
    }
    g.fillStyle = this.col(n - 1); g.fillRect(Math.round(cx) - 1, Math.round(cy) - 1, 2, 2);   // the vanishing point, white hot
    this.hud(g, n);
  }
  drawLife(g, lvl, n) {                                              // LIFE on a floor in perspective: cells born on the hits, their heat their age
    const W2 = 48, H2 = 30;
    if (!this.lifeG) { this.lifeG = new Float32Array(W2 * H2); for (let i = 0; i < W2 * H2; i++) this.lifeG[i] = Math.random() < 0.25 ? 1 : 0; this.lifeAt = 0; }
    const G = this.lifeG;
    if (this.t - this.lifeAt > 0.18 - lvl * 0.08) {                  // a generation each step of the music's pace
      this.lifeAt = this.t; const nx = new Float32Array(W2 * H2);
      for (let y = 0; y < H2; y++) for (let x = 0; x < W2; x++) { let c = 0; for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) if (dx || dy) c += G[((y + dy + H2) % H2) * W2 + (x + dx + W2) % W2] > 0.5 ? 1 : 0; const al = G[y * W2 + x] > 0.5; nx[y * W2 + x] = (al && (c === 2 || c === 3)) || (!al && c === 3) ? (al ? Math.min(1, G[y * W2 + x] + 0.1) : 0.6) : G[y * W2 + x] * 0.5; }
      if (this.flash > 0.9) { const cx0 = (Math.random() * W2) | 0, cy0 = (Math.random() * H2) | 0; for (const [dx, dy] of [[0, 0], [1, 0], [2, 0], [2, -1], [1, -2]]) nx[((cy0 + dy + H2) % H2) * W2 + (cx0 + dx) % W2] = 1; }   // a kick seeds a glider
      this.lifeG = nx;
    }
    g.fillStyle = this.col(0); g.fillRect(0, 0, LW, LH);
    const hz = LH * 0.18 + this.bob * 0.3, rowY = (y) => hz + Math.pow(y / H2, 1.6) * (LH - hz - 4), Lg = this.lifeG;
    for (let y = 0; y < H2; y++) {
      const y0 = rowY(y), y1 = rowY(y + 1), sc = (y + 1) / H2, w = LW * (0.35 + sc * 0.8), x0 = LW / 2 - w / 2;
      for (let x = 0; x < W2; x++) { const v = Lg[y * W2 + x]; if (v < 0.08) continue; g.fillStyle = this.mix(Math.min(1, v * (0.35 + sc * 0.65))); g.fillRect(Math.round(x0 + x / W2 * w), Math.round(y0), Math.max(1, Math.round(w / W2) - 1), Math.max(1, Math.round(y1 - y0) - 1)); }
    }
    this.hud(g, n);
  }
  drawScope(g, lvl, n) {                                             // the formula's oscilloscope: bytebeats drawn as traces receding into the dark
    g.fillStyle = this.col(0); g.fillRect(0, 0, LW, LH);
    const F = [(t) => t * (t >> 5 | t >> 8), (t) => t * ((t >> 9 | t >> 13) & 25 & t >> 6), (t) => (t * 5 & t >> 7) | (t * 3 & t >> 10), (t) => t * (t >> 11 & t >> 8 & 123 & t >> 3)];
    const f = F[Math.floor(this.t / 6) % F.length], T = Math.floor(this.t * 8000);
    for (let k = 11; k >= 0; k--) {
      const z = 1.5 + k * 0.45, y0 = LH * 0.42 + (k - 2) * 6 / z * 3 + this.bob / z, amp = (LH * 0.32) / z, w = LW / z * 1.3, x0 = LW / 2 - w / 2, t0 = T - k * 900;
      g.strokeStyle = this.mix(Math.min(1, 1.3 / z + lvl * 0.2)); g.lineWidth = k === 0 ? 2 : 1; g.beginPath();
      for (let i = 0; i <= 120; i++) { const v = ((f(t0 + i * 4) & 255) / 255 - 0.5) * amp; const x = x0 + i / 120 * w, y = y0 - v; i ? g.lineTo(x, y) : g.moveTo(x, y); }
      g.stroke();
    }
    this.hud(g, n);
  }
  drawOrbit(g, lvl, n) {                                             // ORBIT: bodies on tilted ellipses around a core, sorted by depth, near ones big and hot
    g.fillStyle = this.col(0); g.fillRect(0, 0, LW, LH);
    if (!this.orb) { const r = rnd(5150); this.orb = Array.from({ length: 70 }, () => ({ R: 20 + r() * 110, a: r() * 6.283, sp: (0.2 + r() * 0.8) * (r() < 0.5 ? 1 : -1), tilt: (r() - 0.5) * 1.2, band: (r() * 6) | 0 })); }
    const cx = LW / 2, cy = LH / 2 + this.bob, P = [];
    for (const o of this.orb) { o.a += o.sp * 0.01 * (1 + this.lv[o.band] * 3); const x = Math.cos(o.a) * o.R, z = Math.sin(o.a) * o.R, y = z * Math.sin(o.tilt) * 0.9 + x * Math.sin(o.tilt) * 0.35, d = 1 + z / 160; P.push({ x: cx + x / d, y: cy + y * 0.6 / d, d, o }); }
    g.strokeStyle = this.mix(0.12); for (const R of [40, 80, 120]) { g.beginPath(); g.ellipse(cx, cy, R, R * 0.22, 0, 0, Math.PI * 2); g.stroke(); }
    P.sort((a, b) => b.d - a.d);
    for (const p of P) { if (p.d < 1.02 && p.d > 0.98) continue; const near = Math.max(0, 1.4 - p.d), s = near > 0.55 ? 3 : near > 0.3 ? 2 : 1; g.fillStyle = this.mix(Math.min(1, 0.2 + near * 0.7 + this.lv[p.o.band] * 0.3)); g.fillRect(Math.round(p.x), Math.round(p.y), s, s); }
    const cr = 6 + this.lv[0] * 6 + this.flash * 4, cg = g.createRadialGradient(cx, cy, 0, cx, cy, cr * 2.5); cg.addColorStop(0, this.mix(1)); cg.addColorStop(0.4, this.mix(0.7)); cg.addColorStop(1, "rgba(0,0,0,0)"); g.fillStyle = cg; g.fillRect(cx - cr * 2.5, cy - cr * 2.5, cr * 5, cr * 5);
    this.hud(g, n);
  }
  /* ---- the firmware's own screen as matter: e.screen = () => a canvas (the emulator's, or the FM-1's live screen); each
     frame it is read small (96 x 96, its brightness) and kept for a while (48 frames), and the scenes rebuild it:
     ECHO its past frames receding into a tunnel, POINTS its pixels as a cloud lifted by their brightness, CUT its drawing
     cut by brightness into layers at different depths, SLIT a slit-scan where each column is another moment */
  grab() {
    const c = this.screen && this.screen(); if (!c || !c.width) return false;
    const S = 96; if (!this.fwc) { this.fwc = document.createElement("canvas"); this.fwc.width = this.fwc.height = S; this.fwg = this.fwc.getContext("2d", { willReadFrequently: true }); this.hist = []; }
    try { this.fwg.drawImage(c, 0, 0, S, S); } catch (_) { return false; }
    const d = this.fwg.getImageData(0, 0, S, S).data, L = new Float32Array(S * S);
    for (let i = 0; i < S * S; i++) L[i] = (d[i * 4] * 0.3 + d[i * 4 + 1] * 0.55 + d[i * 4 + 2] * 0.15) / 255;
    this.hist.unshift(L); if (this.hist.length > 48) this.hist.pop();
    return true;
  }
  drawFw(g, lvl, n) {
    g.fillStyle = this.col(0); g.fillRect(0, 0, LW, LH);
    if (!this.grab()) {                                             // no screen yet: a line that says where it comes from
      g.fillStyle = this.col(n - 2); const t = "SCREEN: EMULATOR OR LIVE SCREEN"; for (let i = 0; i < t.length; i++) if (t[i] !== " ") g.fillRect(LW / 2 - t.length * 2 + i * 4, LH / 2, 3, 1 + ((i + Math.floor(this.t * 4)) % 3 === 0 ? 1 : 0));
      return;
    }
    const S = 96, H = this.hist, cx = LW / 2, cy = LH / 2 + this.bob;
    if (this.scene === "fecho") {                                   // the past frames, farther and dimmer the older
      for (let k = Math.min(H.length - 1, 22); k >= 0; k -= (k > 8 ? 2 : 1)) {
        const z = 1 + k * 0.28, size = 150 / z, x0 = cx - size / 2 + Math.sin(this.t * 0.5 + k * 0.3) * k * 1.5, y0 = cy - size / 2 + Math.cos(this.t * 0.4 + k * 0.2) * k, L = H[k], step = Math.max(1, Math.round(S / size)), px = size / S * step;
        for (let y = 0; y < S; y += step) for (let x = 0; x < S; x += step) { const v = L[y * S + x]; if (v < 0.12) continue; g.fillStyle = this.mix(Math.min(1, v * (1.25 / z) + (k === 0 ? this.flash * 0.2 : 0))); g.fillRect(x0 + x * size / S, y0 + y * size / S, Math.max(1, px), Math.max(1, px)); }
        g.strokeStyle = this.mix(0.25 / z + 0.05); g.strokeRect(Math.round(x0) + 0.5, Math.round(y0) + 0.5, Math.round(size), Math.round(size));
      }
    } else if (this.scene === "fpoints") {                         // a cloud: each bright pixel a point, lifted toward the eye by its brightness
      const L = H[0], rot = this.t * 0.25, cs = Math.cos(rot), sn = Math.sin(rot), P = [];
      for (let y = 0; y < S; y += 2) for (let x = 0; x < S; x += 2) { const v = L[y * S + x]; if (v < 0.15) continue; const u = (x - S / 2) / S, w = (y - S / 2) / S, h = v * (0.35 + this.lv[0] * 0.5); const X = u * cs - h * sn, Z = u * sn + h * cs + 1.6; P.push([X, w, Z, v]); }
      P.sort((a, b) => b[2] - a[2]);
      for (const [X, Y, Z, v] of P) { const sx = cx + X / Z * 230, sy = cy + Y / Z * 230, s2 = Z < 1.45 ? 2 : 1; g.fillStyle = this.mix(Math.min(1, v * (1.6 / Z))); g.fillRect(Math.round(sx), Math.round(sy), s2, s2); }
    } else if (this.scene === "fcut") {                            // its drawing cut into bands of brightness, each band a layer at its own depth
      const L = H[0], bands = 4;
      for (let b = 0; b < bands; b++) {
        const z = 1.6 - b * 0.3, size = 150 / z, sway = Math.sin(this.t * 0.5) * (b + 1) * 3 + this.bob * b * 0.5, x0 = cx - size / 2 + sway, y0 = cy - size / 2 + Math.cos(this.t * 0.35) * b * 2, lo = b / bands, hi = (b + 1) / bands;
        g.fillStyle = this.mix(0.15 + b * 0.25 + (b === bands - 1 ? this.flash * 0.15 : 0));
        for (let y = 0; y < S; y++) for (let x = 0; x < S; x++) { const v = L[y * S + x]; if (v > lo + 0.05 && v <= hi + 0.05) g.fillRect(x0 + x * size / S, y0 + y * size / S, Math.ceil(size / S), Math.ceil(size / S)); }
      }
    } else {                                                        // the slit-scan: column x shows the frame from x/2 frames ago
      const size = 160, x0 = cx - size * 0.85, y0 = cy - size / 2;
      for (let x = 0; x < S; x++) { const L = H[Math.min(H.length - 1, Math.floor((x / S) * H.length * (0.6 + lvl * 0.4)))]; for (let y = 0; y < S; y++) { const v = L[y * S + x]; if (v < 0.12) continue; g.fillStyle = this.mix(Math.min(1, v)); g.fillRect(x0 + x * size / S * 1.7, y0 + y * size / S, Math.ceil(size / S * 1.7), Math.ceil(size / S)); } }
    }
  }
  /* every pixel to the palette, an ordered (Bayer 4 x 4) dither between its steps: few colours, gradients as texture */
  quantize() {
    const im = this.g.getImageData(0, 0, LW, LH), d = im.data, P = this.PR, n = P.length, spread = 255 / (n - 1) * 0.9;
    for (let y = 0, i = 0; y < LH; y++) for (let x = 0; x < LW; x++, i += 4) {
      const o = BAYER[(y & 3) * 4 + (x & 3)] * spread, r = d[i] + o, gg = d[i + 1] + o, b = d[i + 2] + o;
      let best = 0, bd = 1e9; for (let k = 0; k < n; k++) { const c = P[k], dd = (c[0] - r) ** 2 + (c[1] - gg) ** 2 + (c[2] - b) ** 2; if (dd < bd) { bd = dd; best = k; } }
      d[i] = P[best][0]; d[i + 1] = P[best][1]; d[i + 2] = P[best][2]; d[i + 3] = 255;
    }
    this.g.putImageData(im, 0, 0);
  }
}
/* any audio (a microphone, the FM-1 over USB, an interface): three bands and their onsets as the visuals' input */
export function audioFeed(ac, src, cb) {
  const an = ac.createAnalyser(); an.fftSize = 1024; an.smoothingTimeConstant = 0.2; src.connect(an);
  const f = new Float32Array(an.frequencyBinCount), bin = ac.sampleRate / an.fftSize, prev = [0, 0, 0], avg = [0.05, 0.05, 0.05];
  const band = (lo, hi) => { let s = 0, n = 0; for (let i = Math.floor(lo / bin); i < Math.min(f.length, hi / bin); i++) { s += Math.pow(10, f[i] / 20); n++; } return n ? s / n : 0; };
  const id = setInterval(() => {
    an.getFloatFrequencyData(f);
    const b = [band(30, 150), band(150, 2000), band(5000, 14000)].map((x) => Math.min(1, x * 40)); let hits = 0;
    b.forEach((v, i) => { avg[i] = avg[i] * 0.95 + v * 0.05; if (v - prev[i] > 0.12 && v > avg[i] * 1.4) hits |= [1, 2, 4][i]; prev[i] = v; });
    cb({ levels: [b[0], b[0], b[1], b[1], b[2], b[2]], hits });
  }, 30);
  return () => { clearInterval(id); try { src.disconnect(an); } catch (_) {} };
}
