// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant)
// JIANT EYES, PRISMA: the visuals' engine rethought after the owner's references. Two layers, apart:
//   MOTION  what moves, with the music, as plain primitives (dots, lines, filled shapes) in a unit space: a SWARM of dots,
//           a SPHERE of points, a LATTICE turning, a TUNNEL of squares, ORBITS, floating SHAPES, WAVES, a HIVE of
//           hexagons, BLOBS, a BURST of swooshes and bits out of a centre
//   FINISH  how it is printed, one per reference: SPRINKLE rounded flat bits on black; CONFETTI flat dots on green; POP a
//           flat illustration, two-tone swooshes, stars, dashes; MOSAIC coarse pixels in five colours among squiggles and
//           little squares; NEON lines drawn by hand and boiling; RGB bars smeared out of each point; TEXT the picture as
//           coloured characters; GRAIN gradient fills, white lines, grain; STREAK spectral streaks; HUD a vector screen
//           glowing in its frame; STRATA each shape stacked navy to white; BLOOM soft lobes of light; REGISTER white
//           shapes printed out of register in red, blue and yellow
// Any motion in any finish: a world is the pair. The music reaches both: the six levels move the parts (each part has its
// track), a kick pushes the motion and the finish (a burst, a swell, more boil, wider misregistration), a snare/hat adds.
import { grain } from "./overprint.js";

const TAU = Math.PI * 2;
const hsh = (a, b, c) => { const x = Math.sin(a * 127.1 + b * 311.7 + c * 74.7) * 43758.5453; return x - Math.floor(x); };
export const MOTIONS = ["swarm", "sphere", "lattice", "tunnel", "orbits", "shapes", "waves", "hive", "blobs", "burst"];
export const FINISHES = ["sprinkle", "confetti", "pop", "mosaic", "neon", "rgb", "text", "grain", "streak", "hud", "strata", "bloom", "register"];
// the worlds offered by name: each finish with the motions it suits best
const PAIRS = { sprinkle: ["sphere", "burst", "swarm"], confetti: ["swarm", "sphere", "burst"], pop: ["burst", "shapes", "orbits"], mosaic: ["blobs", "swarm", "burst"],
  neon: ["tunnel", "waves", "orbits"], rgb: ["lattice", "sphere"], text: ["waves", "tunnel", "blobs"], grain: ["shapes", "orbits"], streak: ["burst", "swarm", "tunnel"],
  hud: ["tunnel", "orbits", "lattice"], strata: ["shapes", "hive"], bloom: ["waves", "blobs"], register: ["hive", "shapes", "swarm"] };
export const FLAT = [];
for (const f of FINISHES) for (const m of PAIRS[f]) FLAT.push(`p_${f}_${m}`);
const ES = { swarm: "enjambre", sphere: "esfera", lattice: "retícula", tunnel: "túnel", orbits: "órbitas", shapes: "formas", waves: "ondas", hive: "panal", blobs: "manchas", burst: "estallido" };
const EF = { sprinkle: "Granas", confetti: "Confeti", pop: "Pop", mosaic: "Mosaico", neon: "Neón", rgb: "RGB", text: "Texto", grain: "Grano", streak: "Estela", hud: "HUD", strata: "Estratos", bloom: "Brillo", register: "Registro" };
export const flatName = (sc) => { const [, f, m] = sc.split("_"); return `Prisma · ${EF[f] || f} · ${ES[m] || m}`; };

/* ---- MOTION: each returns its primitives every frame. A primitive: { k: "dot", x, y, r, c, a? } | { k: "line", p: [[x,y]..],
   c, w, closed } | { k: "fill", p: [[x,y]..], c, c2? } | { k: "blob", x, y, rx, ry, c }. Units: the screen's short side is 2
   (x within ±W/S, y within ±H/S). c: the track, 0..5. */
function motionInit(kind, r) {
  const m = { kind, t: 0 };
  if (kind === "swarm") m.d = Array.from({ length: 170 }, (_, i) => ({ x: (r() - 0.5) * 2, y: (r() - 0.5) * 1.6, vx: 0, vy: 0, c: i % 6, s: 0.4 + r() * 0.9, hr: r() < 0.6 ? Math.pow(r(), 1.5) * 0.45 : 0.4 + r() * 0.9, a: r() * TAU, va: (r() - 0.5) * 0.6, o: r() * TAU }));
  if (kind === "sphere") m.d = Array.from({ length: 700 }, (_, i) => { const y = 1 - (i + 0.5) / 350, rr = Math.sqrt(Math.max(0, 1 - y * y)), a = i * 2.39996, d = 0.55 + Math.pow(r(), 0.4) * 0.45; return { x: Math.cos(a) * rr * d, y: y * d, z: Math.sin(a) * rr * d, c: (r() * 6) | 0, o: r() * TAU, l: r() < 0.35 ? 1 + r() * 2.5 : 0, b: 0 }; }).filter((p) => Math.abs(p.y) <= 1);
  if (kind === "blobs") m.d = Array.from({ length: 9 }, (_, i) => ({ x: (r() - 0.5) * 1.8, y: (r() - 0.5) * 1.4, vx: (r() - 0.5) * 0.1, vy: (r() - 0.5) * 0.1, R: 0.15 + r() * 0.2, c: i % 6, ph: r() * TAU }));
  if (kind === "shapes") m.d = Array.from({ length: 8 }, (_, i) => ({ x: (r() - 0.5) * 1.8, y: (r() - 0.5) * 1.3, s: 0.12 + r() * 0.2, n: [3, 4, 5, 6, 8, 40, 16, 4][i], star: i === 6, a: r() * TAU, va: (r() - 0.5) * 0.5, c: i % 6, ph: r() * TAU }));
  if (kind === "orbits") m.d = Array.from({ length: 6 }, (_, i) => ({ R: 0.18 + i * 0.13, a: r() * TAU, w: (0.4 + r() * 0.8) * (i % 2 ? 1 : -1), tilt: 0.3 + r() * 0.25, s: 0.025 + r() * 0.03, c: i % 6 }));
  if (kind === "burst") {
    m.sw = Array.from({ length: 9 }, (_, i) => ({ a: i / 9 * TAU + r() * 0.4, L: 0.6 + r() * 0.8, w: 0.06 + r() * 0.1, bend: (r() - 0.5) * 1.6, c: i % 6, ph: r() * TAU }));
    m.bits = Array.from({ length: 46 }, () => ({ a: r() * TAU, d: r() * 1.4, v: 0.1 + r() * 0.3, kind: (r() * 5) | 0, s: 0.02 + r() * 0.04, c: (r() * 6) | 0, rot: r() * TAU }));
  }
  return m;
}
function motion(m, dt, lv, kick, hit, r, A) {
  m.t += dt; const t = m.t, P = [], mood = (lv[0] + lv[1] + lv[2] + lv[3] + lv[4] + lv[5]) / 6;
  const poly = (x, y, R, n, rot, sq = 1, star = 0) => { const p = []; const N = star ? n * 2 : n; for (let i = 0; i < N; i++) { const a = rot + i / N * TAU, rr = star && i % 2 ? R * 0.45 : R; p.push([x + Math.cos(a) * rr, y + Math.sin(a) * rr * sq]); } return p; };
  if (m.kind === "swarm") {                                         // confetti: dots held around a centre, thrown by the kick, settling back
    for (const d of m.d) {
      d.a += d.va * dt * (1 + mood); const hx = Math.cos(d.a) * d.hr * 1.1, hy = Math.sin(d.a) * d.hr * 0.85 - (d.hr < 0.45 ? 0 : 0);
      if (hit & 1) { const a = Math.atan2(d.y, d.x) + (r() - 0.5) * 1.2, f = (0.5 + r() * 1.6) * (1 - Math.min(0.8, d.hr)); d.vx += Math.cos(a) * f; d.vy += Math.sin(a) * f; }
      d.vx += (hx - d.x) * 2.2 * dt; d.vy += (hy - d.y) * 2.2 * dt; d.vx *= Math.pow(0.25, dt); d.vy *= Math.pow(0.25, dt);
      d.x += d.vx * dt; d.y += d.vy * dt;
      P.push({ k: "dot", x: d.x, y: d.y, r: 0.022 * d.s * (1 + lv[d.c] * 0.8), c: d.c, vx: d.vx, vy: d.vy, o: d.o });
    }
  } else if (m.kind === "sphere") {                                 // a ball of bits on its shell and inside, turning; the kick throws them out a little
    const ry = t * 0.3, rx = 0.35 + Math.sin(t * 0.17) * 0.2, cY = Math.cos(ry), sY = Math.sin(ry), cX = Math.cos(rx), sX = Math.sin(rx), R = 0.88 * (1 + kick * 0.08), Q = [];
    for (const p of m.d) {
      if (hit & 1) p.b = Math.max(p.b, 0.1 + r() * 0.25 * (1 + mood)); p.b *= Math.pow(0.08, dt);
      const w = 1 + p.b + lv[p.c] * 0.06, x = p.x * w, y = p.y * w, z = p.z * w;
      const X = x * cY - z * sY, Z0 = x * sY + z * cY, Y = y * cX - Z0 * sX, Z = y * sX + Z0 * cX;
      Q.push({ k: "dot", x: X * R, y: Y * R, z: Z, r: 0.013 * (1.15 - Z * 0.25), c: p.c, l: p.l, a: Math.atan2(Y, X) + p.o * 0.4, vx: -X * 0.2, vy: Y * 0.2 });
    }
    Q.sort((a, b) => b.z - a.z); P.push(...Q);
  } else if (m.kind === "lattice") {                                 // a ball of points on a grid, turning
    const N = 7, ry = t * 0.35 + kick * 0.3, rx = 0.5 + Math.sin(t * 0.2) * 0.3, cY = Math.cos(ry), sY = Math.sin(ry), cX = Math.cos(rx), sX = Math.sin(rx), Q = [];
    for (let i = 0; i < N; i++) for (let j = 0; j < N; j++) for (let k = 0; k < N; k++) {
      let x = (i / (N - 1) - 0.5) * 2, y = (j / (N - 1) - 0.5) * 2, z = (k / (N - 1) - 0.5) * 2; if (x * x + y * y + z * z > 1.15) continue;
      const c = (i + j + k) % 6, w = 1 + lv[c] * 0.25; x *= w; y *= w; z *= w;
      const X = x * cY - z * sY, Z0 = x * sY + z * cY, Y = y * cX - Z0 * sX, Z = y * sX + Z0 * cX; Q.push([X, Y, Z, c]);
    }
    Q.sort((a, b) => b[2] - a[2]);
    const R = 0.6 * (1 + kick * 0.15);
    for (const [X, Y, Z, c] of Q) { const f = 2.4 / (2.4 + Z); P.push({ k: "dot", x: X * R * f, y: Y * R * f, r: 0.02 * f, c, z: Z, vx: -Math.sin(ry) * 0.3, vy: 0 }); }
  } else if (m.kind === "tunnel") {                                  // squares turning, coming toward the eye
    const sp = 0.08 * (1 + mood * 2 + kick * 3); m.z = (m.z || 0) + dt * sp;
    for (let k = 11; k >= 0; k--) { const z = (k / 12 + m.z) % 1, R = 0.08 + z * z * 1.4, rot = z * 1.8 + t * 0.2 + kick * 0.3, c = k % 6; P.push({ k: "line", p: poly(Math.sin(t * 0.3) * z * 0.1, 0, R * (1 + lv[c] * 0.1), 4, rot), c, w: 0.5 + z * 1.5, closed: true, z }); }
    for (let k = 0; k < 4; k++) { const a = k / 4 * TAU + 0.785; P.push({ k: "line", p: [[0, 0], [Math.cos(a) * 2, Math.sin(a) * 1.4]], c: 5, w: 0.5, dash: true }); }
  } else if (m.kind === "orbits") {
    P.push({ k: "dot", x: 0, y: 0, r: 0.07 * (1 + kick * 0.3), c: 1 });
    for (const o of m.d) {
      o.a += o.w * dt * (0.5 + mood * 1.5 + kick * 2);
      P.push({ k: "line", p: Array.from({ length: 48 }, (_, i) => [Math.cos(i / 48 * TAU) * o.R * 1.3, Math.sin(i / 48 * TAU) * o.R * o.tilt * 1.3]), c: o.c, w: 0.5, closed: true });
      P.push({ k: "dot", x: Math.cos(o.a) * o.R * 1.3, y: Math.sin(o.a) * o.R * o.tilt * 1.3, r: o.s * (1 + lv[o.c] * 0.6), c: o.c, vx: -Math.sin(o.a) * o.w, vy: Math.cos(o.a) * o.w * o.tilt });
    }
  } else if (m.kind === "shapes") {
    for (const s of m.d) {
      s.a += s.va * dt * (1 + kick * 3);
      const x = s.x + Math.sin(t * 0.2 + s.ph) * 0.12, y = s.y + Math.cos(t * 0.17 + s.ph) * 0.1, R = s.s * (1 + lv[s.c] * 0.35 + kick * 0.12);
      P.push({ k: "fill", p: poly(x, y, R, s.n, s.a, 1, s.star), c: s.c, cx: x, cy: y, R });
    }
    P.push({ k: "line", p: Array.from({ length: 64 }, (_, i) => { const a = i / 64 * TAU; return [Math.cos(a) * 1.0 * Math.cos(t * 0.1) - Math.sin(a) * 0.25 * Math.sin(t * 0.1), Math.cos(a) * 1.0 * Math.sin(t * 0.1) + Math.sin(a) * 0.25 * Math.cos(t * 0.1)]; }), c: 5, w: 0.6, closed: true });
  } else if (m.kind === "waves") {                                   // lines along, swelling with their track; lobes travelling
    for (let k = 0; k < 6; k++) {
      const y0 = (k - 2.5) * 0.22, amp = 0.05 + lv[k] * 0.35 + kick * 0.1 * Math.sin(k);
      P.push({ k: "line", p: Array.from({ length: 90 }, (_, i) => { const u = i / 89, x = (u - 0.5) * 2 * A; return [x, y0 + Math.sin(u * TAU * (1.5 + k * 0.4) + t * (1.2 + k * 0.3)) * amp * Math.sin(u * Math.PI)]; }), c: k, w: 1 });
    }
    for (let k = 0; k < 7; k++) { const x = ((k / 7 + t * 0.03) % 1 - 0.5) * 2 * A, h = 0.15 + lv[k % 6] * 0.6 + kick * 0.2 * (Math.abs(x) < 0.3); P.push({ k: "blob", x, y: 0, rx: 0.12, ry: h, c: k % 6 }); }
  } else if (m.kind === "hive") {
    const R = 0.2, dx = R * 2.3, dy = R * 2;
    for (let row = -4; row <= 4; row++) for (let col = -6; col <= 6; col++) {
      if (hsh(row, col, 3) < 0.25) continue; const x = col * dx + (row & 1 ? dx / 2 : 0) + Math.sin(t * 0.3 + row) * 0.04, y = row * dy, c = (row * 3 + col + 60) % 6;
      if (Math.abs(x) > A + R || Math.abs(y) > 1.3) continue;
      P.push({ k: "fill", p: poly(x, y, R * (1 + lv[c] * 0.15 + kick * 0.08), 6, Math.PI / 6 + Math.sin(t * 0.4 + col) * 0.12), c, cx: x, cy: y, R });
    }
  } else if (m.kind === "blobs") {
    for (const b of m.d) {
      b.x += b.vx * dt; b.y += b.vy * dt; if (Math.abs(b.x) > A * 0.85) b.vx = -b.vx; if (Math.abs(b.y) > 0.8) b.vy = -b.vy;
      if (hit & 1) { b.vx += (r() - 0.5) * 0.3; b.vy += (r() - 0.5) * 0.3; } b.vx *= Math.pow(0.7, dt); b.vy *= Math.pow(0.7, dt);
      const R = b.R * (1 + lv[b.c] * 0.6 + kick * 0.2) * (1 + 0.08 * Math.sin(t + b.ph));
      P.push({ k: "fill", p: Array.from({ length: 28 }, (_, i) => { const a = i / 28 * TAU, w = 1 + 0.12 * Math.sin(a * 3 + t + b.ph) + 0.08 * Math.sin(a * 5 - t * 1.3); return [b.x + Math.cos(a) * R * w, b.y + Math.sin(a) * R * w]; }), c: b.c, cx: b.x, cy: b.y, R });
    }
  } else if (m.kind === "burst") {                                   // swooshes out of a centre, waving; bits flying out and coming round again
    const rot = t * 0.06;
    for (const s of m.sw) {
      const L = s.L * (1 + lv[s.c] * 0.35 + kick * 0.25), a0 = s.a + rot, pts = [], back = [], N = 18;
      for (let i = 0; i <= N; i++) { const u = i / N, a = a0 + s.bend * u * u + Math.sin(t * 1.3 + s.ph + u * 3) * 0.08, d = 0.12 + u * L, w = s.w * Math.sin(Math.min(1, u * 1.3) * Math.PI) * (0.4 + u);
        const x = Math.cos(a) * d, y = Math.sin(a) * d, nx = -Math.sin(a) * w, ny = Math.cos(a) * w; pts.push([x + nx, y + ny]); back.unshift([x - nx * 0.6, y - ny * 0.6]); }
      P.push({ k: "fill", p: [...pts, ...back], c: s.c, c2: (s.c + 2) % 6, cx: 0, cy: 0, R: L * 0.5, swoosh: true });
    }
    for (const b of m.bits) {
      b.d += b.v * dt * (1 + mood + kick * 4); b.rot += dt; if (b.d > 1.6) { b.d = 0.1; b.a = r() * TAU; }
      const x = Math.cos(b.a) * b.d * A * 0.9, y = Math.sin(b.a) * b.d * 0.9, s = b.s * (0.6 + b.d * 0.6);
      if (b.kind === 0) P.push({ k: "dot", x, y, r: s * 0.6, c: b.c, vx: Math.cos(b.a), vy: Math.sin(b.a) });
      else if (b.kind === 1) P.push({ k: "line", p: [[x, y], [x + Math.cos(b.a) * s * 3, y + Math.sin(b.a) * s * 3]], c: b.c, w: 1.2 });
      else if (b.kind === 2) P.push({ k: "fill", p: poly(x, y, s, 5, b.rot, 1, 1), c: 1, cx: x, cy: y, R: s });
      else if (b.kind === 3) P.push({ k: "fill", p: poly(x, y, s * 0.8, 40, 0), c: b.c, cx: x, cy: y, R: s * 0.8 });
      else P.push({ k: "line", p: Array.from({ length: 8 }, (_, i) => [x + Math.cos(b.a) * s * i * 0.4 + Math.sin(i * 1.6 + t * 4) * s * 0.3 * -Math.sin(b.a), y + Math.sin(b.a) * s * i * 0.4 + Math.sin(i * 1.6 + t * 4) * s * 0.3 * Math.cos(b.a)]), c: b.c, w: 1 });
    }
    P.push({ k: "fill", p: poly(0, 0, 0.1 * (1 + kick * 0.4), 40, 0, 0.7), c: 5, cx: 0, cy: 0, R: 0.1, core: true });
  }
  return P;
}

/* ---- FINISH: the palettes after the references; the six track colours and a ground */
const PAL = {
  sprinkle: { bg: "#000000", c: ["#ee1c25", "#ffc21a", "#1f6fff", "#ffffff", "#ff7fe0", "#ffc21a"] },
  confetti: { bg: "#14972f", c: ["#1c1a4a", "#ffffff", "#ff5a36", "#1fc3e8", "#f2b51c", "#8e2ab8"] },
  pop: { bg: "#151413", c: ["#ff5a36", "#5a78ff", "#ffffff", "#ffc0c8", "#f2c21c", "#a8f0c0"], c2: ["#5a78ff", "#ff5a36", "#ffc0c8", "#ff5a36", "#1f8a4a", "#1f8a4a"] },
  mosaic: { bg: "#000000", c: ["#e8150f", "#2556a6", "#f5b51c", "#1a8a3c", "#ffffff", "#2556a6"] },
  neon: { bg: "#050505", c: ["#2a8fff", "#ffd21a", "#ff2e4a", "#ff3fbf", "#1fa84a", "#f2ecdc"] },
  rgb: { bg: "#000000", c: ["#0024ff", "#00ff60", "#ffff00", "#ff1a00", "#00e0ff", "#ffffff"] },
  text: { bg: "#000000", c: ["#a65cff", "#ff9a3a", "#9af0c8", "#e8361c", "#ffffff", "#ff5a8a"] },
  grain: { bg: "#0b0a12", c: [["#ff3b2e", "#ffb21a"], ["#ff5aa8", "#7ad8ff"], ["#ffe14d", "#f2ecdc"], ["#2a6cff", "#7ae0ff"], ["#c8ff2a", "#2affc8"], ["#9d5bff", "#ff8fd8"]] },
  streak: { bg: "#020205", c: ["#ff2a1a", "#ffb21a", "#fff27a", "#5cf0ff", "#3a5aff", "#ff5ad8"] },
  hud: { bg: "#03081a", c: ["#9affd0", "#5cf0ff", "#b8ffd8", "#ff6a4a", "#2a5cff", "#9affd0"] },
  strata: { bg: "#000000", c: ["#0a0f2a", "#1c2a6a", "#3a4ea8", "#6a6ec0", "#a0587a", "#c8485a", "#e07a7a", "#f0a8a8", "#f8d0c8", "#ffe0d0", "#fff4ec", "#ffffff"] },
  bloom: { bg: "#2a5468", c: [["#ffb05a", "#ff7a5a", "#d080ff", "#3a6aff"], ["#0a0a20", "#ff8a3a", "#ff9ad8", "#3a6aff"]] },
  register: { bg: "#0b0b10", c: ["#1f6bff", "#ff2a2a", "#ffe02a"] },
};

export function drawFlat(e, dt) {
  if (!e.prisma) { const [, f, m] = e.scene.split("_"); e.prisma = { f, m: motionInit(m, e.r), t: 0, kick: 0, snare: 0, boil: 0, bt: 0 }; }
  const s = e.prisma, g = e.og, W = e.W, H = e.H, S = Math.min(W, H), lv = e.lv, h = e.ohits | 0; e.ohits = 0;
  s.t += dt; const t = s.t, r = e.r, F = s.f;
  if (h & 1) s.kick = 1; if (h & 6) s.snare = 1;
  s.kick *= Math.pow(0.04, dt); s.snare *= Math.pow(0.05, dt);
  for (let i = 0; i < 6; i++) lv[i] *= Math.pow(0.3, dt);
  const mood = (lv[0] + lv[1] + lv[2] + lv[3] + lv[4] + lv[5]) / 6, A = W / S;
  const prims = motion(s.m, dt, lv, s.kick, h, r, A);
  const cx = W / 2, cy = H * (e.ocy ?? 0.5), U = S / 2, LW = Math.max(1.2, S * 0.004);
  const X = (x) => cx + x * U, Y = (y) => cy + y * U;
  g.setTransform(1, 0, 0, 1, 0, 0); g.globalAlpha = 1; g.globalCompositeOperation = "source-over"; g.filter = "none"; g.shadowBlur = 0; g.setLineDash([]);
  g.lineCap = "round"; g.lineJoin = "round"; g.imageSmoothingEnabled = true;
  const pal = PAL[F];
  // the plain way to lay the primitives on a context (x(), y() to its pixels; colour by index)
  const lay = (c, P, xf, yf, col, sc = 1, opt = {}) => {
    for (const p of P) {
      const cc = col(p.c, p);
      if (p.k === "dot") { c.fillStyle = cc; c.beginPath(); c.arc(xf(p.x), yf(p.y), Math.max(0.5, p.r * U * sc), 0, TAU); c.fill(); }
      else if (p.k === "blob") { c.fillStyle = cc; c.beginPath(); c.ellipse(xf(p.x), yf(p.y), p.rx * U * sc, p.ry * U * sc, 0, 0, TAU); c.fill(); }
      else { c.beginPath(); p.p.forEach(([x, y], i) => (i ? c.lineTo(xf(x), yf(y)) : c.moveTo(xf(x), yf(y)))); if (p.k === "fill" || p.closed) c.closePath();
        if (p.k === "fill") { c.fillStyle = cc; c.fill(); } else { c.strokeStyle = cc; c.lineWidth = Math.max(1, (opt.w || LW) * (p.w || 1) * sc); c.stroke(); } }
    }
  };
  const low = (k) => { const w = Math.max(16, Math.round(W / k)), hh = Math.max(9, Math.round(H / k)); if (!s.low || s.low.width !== w || s.low.height !== hh) { s.low = document.createElement("canvas"); s.low.width = w; s.low.height = hh; } const c = s.low.getContext("2d", { willReadFrequently: true }); c.setTransform(1, 0, 0, 1, 0, 0); c.globalCompositeOperation = "source-over"; c.globalAlpha = 1; c.lineCap = "round"; c.lineJoin = "round"; return [s.low, c, w / W]; };
  const fill = (c, col) => { c.fillStyle = col; c.fillRect(0, 0, W, H); };

  if (F === "sprinkle") {                                            // rounded flat bits: dots or short capsules, lines as dashes of capsules
    fill(g, pal.bg);
    for (const p of prims) {
      const cc = pal.c[p.c % 6];
      if (p.k === "dot") { const len = (p.l || 0) * p.r * U, a = p.a ?? p.o ?? Math.atan2(p.vy || 0, p.vx || 1), w = p.r * U * 1.5;
        g.strokeStyle = cc; g.lineWidth = Math.max(1.5, w); g.beginPath(); g.moveTo(X(p.x) - Math.cos(a) * len, Y(p.y) - Math.sin(a) * len); g.lineTo(X(p.x) + Math.cos(a) * len + 0.01, Y(p.y) + Math.sin(a) * len); g.stroke(); }
      else if (p.k === "line") { g.setLineDash([LW * 2.5, LW * 3]); lay(g, [p], X, Y, () => cc, 1, { w: LW * 2.2 }); g.setLineDash([]); }
      else lay(g, [p], X, Y, () => (p.core ? "#ffffff" : cc));
    }
  } else if (F === "confetti") {                                     // flat dots on green; shapes as clusters of dots
    fill(g, pal.bg);
    for (const p of prims) {
      if (p.k === "dot") lay(g, [p], X, Y, (i) => pal.c[i % 6], 1.7);
      else if (p.k === "line") { const n = p.p.length; for (let i = 0; i < n; i += Math.max(1, n / 10 | 0)) { const [x, y] = p.p[i]; g.fillStyle = pal.c[(p.c + i) % 6]; g.beginPath(); g.arc(X(x), Y(y), LW * 1.4, 0, TAU); g.fill(); } }
      else { const R = (p.R ?? p.ry ?? 0.1), n = Math.min(14, 3 + (R * 30) | 0); for (let i = 0; i < n; i++) { const a = hsh(i, p.c, 3) * TAU, d = Math.sqrt(hsh(i, p.c, 5)) * R; g.fillStyle = pal.c[(p.c + i) % 6]; g.beginPath(); g.arc(X((p.cx ?? p.x) + Math.cos(a) * d), Y((p.cy ?? p.y) + Math.sin(a) * d), S * 0.012 * (0.6 + hsh(i, 1, p.c)), 0, TAU); g.fill(); } }
    }
  } else if (F === "pop") {                                          // a flat illustration: swooshes in two tones, white strokes, a core, stars and bits
    fill(g, pal.bg);
    for (const p of prims) {
      if (p.k === "fill" && p.swoosh) {                              // the second tone along one edge, then the body
        lay(g, [p], (x) => X(x) + LW * 2.5, (y) => Y(y) + LW * 2.5, () => pal.c2[p.c % 6]); lay(g, [p], X, Y, () => pal.c[p.c % 6]);
        g.fillStyle = pal.c2[p.c % 6]; for (let i = 3; i < p.p.length / 2 - 2; i += 4) { const [x, y] = p.p[i]; g.beginPath(); g.arc(X(x * 0.97), Y(y * 0.97), LW * 2.2, 0, TAU); g.fill(); }
      } else if (p.k === "fill" && p.core) { g.fillStyle = "#ffc0c8"; star(g, X(0), Y(0), (p.R ?? 0.1) * U * 2, 12, 0.55, t * 0.3); g.fill(); lay(g, [p], X, Y, () => "#ffffff"); g.strokeStyle = "#1c1a4a"; g.lineWidth = LW; g.beginPath(); g.moveTo(X(0), Y(0.06)); g.lineTo(X(0), Y(-0.04)); g.stroke(); }
      else if (p.k === "line") lay(g, [p], X, Y, () => pal.c[(p.c + 4) % 6], 1, { w: LW * 1.2 });
      else lay(g, [p], X, Y, (i) => pal.c[i % 6]);
    }
  } else if (F === "neon") {                                         // lines by hand: every primitive as a jittered stroke, nine drawings a second
    fill(g, pal.bg); s.bt += dt; if (s.bt > 1 / 9) { s.bt = 0; s.boil++; }
    const J = (0.008 + mood * 0.012 + s.kick * 0.025) * U;
    let k = 0;
    for (const p of prims) {
      k++; g.strokeStyle = pal.c[p.c % 6]; g.lineWidth = LW * (0.9 + hsh(k, s.boil, 9) * 0.7); g.beginPath();
      const pts = p.k === "dot" || p.k === "blob" ? Array.from({ length: 10 }, (_, i) => { const a = i / 9 * TAU * 1.1 + hsh(k, 2, s.boil); const rx = p.k === "dot" ? p.r * 1.2 : p.rx, ry = p.k === "dot" ? p.r * 1.2 : p.ry; return [p.x + Math.cos(a) * rx, p.y + Math.sin(a) * ry]; })
        : p.p.length < 8 ? p.p.flatMap(([x, y], i, a) => { const [x2, y2] = a[(i + 1) % a.length]; return i === a.length - 1 && !(p.closed || p.k === "fill") ? [[x, y]] : [[x, y], [(x * 2 + x2) / 3, (y * 2 + y2) / 3], [(x + x2 * 2) / 3, (y + y2 * 2) / 3]]; }) : p.p;
      pts.forEach(([x, y], i) => { const jx = (hsh(k, i, s.boil) - 0.5) * J * 2, jy = (hsh(i, k, s.boil + 7) - 0.5) * J * 2; i ? g.lineTo(X(x) + jx, Y(y) + jy) : g.moveTo(X(x) + jx, Y(y) + jy); });
      if (p.closed || p.k === "fill") g.closePath(); g.stroke();
    }
  } else if (F === "mosaic") {                                       // drawn small, then each pixel to the nearest of five colours, upscaled square; squiggles over
    const [L, c, k] = low(Math.max(6, S / 64));
    c.fillStyle = "#000"; c.fillRect(0, 0, L.width, L.height);
    lay(c, prims, (x) => X(x) * k, (y) => Y(y) * k, (i) => pal.c[i % 6], k * 1.6, { w: LW * 3 });
    const im = c.getImageData(0, 0, L.width, L.height), d = im.data, PR = [[0, 0, 0], ...pal.c.map((x) => [1, 3, 5].map((j) => parseInt(x.slice(j, j + 2), 16)))];
    for (let i = 0, n = 0; i < d.length; i += 4, n++) { let best = 0, bd = 1e9; const o = (hsh(n, 0, 1) - 0.5) * 90; for (let q = 0; q < PR.length; q++) { const C = PR[q], dd = (C[0] - d[i] - o) ** 2 + (C[1] - d[i + 1] - o) ** 2 + (C[2] - d[i + 2] - o) ** 2; if (dd < bd) { bd = dd; best = q; } } d[i] = PR[best][0]; d[i + 1] = PR[best][1]; d[i + 2] = PR[best][2]; d[i + 3] = 255; }
    c.putImageData(im, 0, 0); g.imageSmoothingEnabled = false; g.drawImage(L, 0, 0, W, H); g.imageSmoothingEnabled = true;
    const C = W / L.width; g.lineWidth = Math.max(1, C * 0.15);
    for (let n = 0; n < 60; n++) { const i = (hsh(n, 4, Math.floor(t * 3)) * L.width) | 0, j = (hsh(n, 5, Math.floor(t * 3)) * L.height) | 0, q = (j * L.width + i) * 4; if (d[q] + d[q + 1] + d[q + 2] === 0) continue; g.strokeStyle = n % 3 ? "#ffffff" : "#000"; g.strokeRect(i * C + C * 0.2, j * C + C * 0.2, C * 0.6, C * 0.6); }
    g.lineWidth = Math.max(1, S * 0.0018);
    for (let n = 0; n < 320; n++) { const x = hsh(n, 1, 1) * W, y = hsh(n, 2, 2) * H, a = hsh(n, 3, 3) * TAU + Math.sin(t * 2 + n) * 1.2, l = S * (0.008 + hsh(n, 4, 4) * 0.012) * (1 + mood); g.strokeStyle = ["#f5b51c", "#ffffff", "#2556a6", "#e8150f"][n % 4]; g.beginPath(); g.moveTo(x, y); g.quadraticCurveTo(x + Math.cos(a + 1) * l, y + Math.sin(a + 1) * l, x + Math.cos(a) * l * 1.6, y + Math.sin(a) * l * 1.6); g.stroke(); }
  } else if (F === "rgb") {                                          // each primitive smeared into bars of primaries, on a coarse pixel grid
    const [L, c, k] = low(Math.max(4, S / 110));
    c.fillStyle = "#000"; c.fillRect(0, 0, L.width, L.height); c.globalCompositeOperation = "lighter";
    const sm = 1.5 + mood * 3 + s.kick * 4;
    for (let b = 0; b < 4; b++) lay(c, prims, (x) => (X(x) + (b - 1.5) * sm * S * 0.004) * k, (y) => Y(y) * k + (b % 2), () => pal.c[b], k * 0.9);
    c.globalCompositeOperation = "source-over"; g.imageSmoothingEnabled = false; g.drawImage(L, 0, 0, W, H); g.imageSmoothingEnabled = true;
  } else if (F === "text") {                                         // the picture read as a grid of characters in its colours
    const cols = 64, cw = W / cols, rows = Math.ceil(H / cw);
    const [L, c, k] = low(cw); c.fillStyle = "#000"; c.fillRect(0, 0, L.width, L.height);
    lay(c, prims, (x) => X(x) * k, (y) => Y(y) * k, (i) => pal.c[i % 6], k * 1.8, { w: LW * 3 });
    const d = c.getImageData(0, 0, L.width, L.height).data, GL = "2▼◖F@■▄▌/(=Ш3TM#◢♥%&*", st = Math.floor(t * 6);
    fill(g, pal.bg); g.font = `700 ${cw * 1.05}px ui-monospace, Menlo, monospace`; g.textBaseline = "top";
    for (let j = 0; j < Math.min(rows, L.height); j++) {
      const band = hsh(j, 9, Math.floor(t * 0.7)); if (band < 0.06 + s.snare * 0.2) { g.fillStyle = pal.c[(j + st) % 6]; g.fillRect(0, j * cw, W, cw); continue; }
      for (let i = 0; i < Math.min(cols, L.width); i++) { const q = (j * L.width + i) * 4; if (d[q] + d[q + 1] + d[q + 2] < 60) { if (hsh(i, j, st) < 0.02) { g.fillStyle = "#333"; g.fillText(".", i * cw, j * cw); } continue; }
        g.fillStyle = `rgb(${d[q]},${d[q + 1]},${d[q + 2]})`; g.fillText(GL[(hsh(i, j, (st >> 1) + (band > 0.8 ? st : 0)) * GL.length) | 0], i * cw, j * cw); }
    }
  } else if (F === "grain") {                                        // gradient fills, white lines, sparkles, grain
    fill(g, pal.bg); g.fillStyle = "#14121c"; g.beginPath(); g.arc(cx, cy, S * 0.48, 0, TAU); g.fill();
    for (const p of prims) {
      const [a, b] = pal.c[p.c % 6];
      if (p.k === "line") { g.strokeStyle = "#f2ecdc"; g.lineWidth = LW * 0.8; g.beginPath(); p.p.forEach(([x, y], i) => (i ? g.lineTo(X(x), Y(y)) : g.moveTo(X(x), Y(y)))); if (p.closed) g.closePath(); g.stroke(); continue; }
      const px = X(p.cx ?? p.x), py = Y(p.cy ?? p.y), R = Math.max(1, (p.R ?? p.r ?? p.ry) * U), gr = g.createLinearGradient(px - R, py - R, px + R, py + R); gr.addColorStop(0, a); gr.addColorStop(1, b);
      lay(g, [p], X, Y, () => gr);
    }
    g.fillStyle = "#ffffff"; for (let k = 0; k < 4; k++) { star(g, W * hsh(k, 1, 2), H * hsh(k, 3, 4), S * 0.014 * (0.6 + 0.6 * Math.abs(Math.sin(t * 1.5 + k)) + s.snare), 4, 0.18, 0); g.fill(); }
    grain(g, W, H, t);
  } else if (F === "streak") {                                       // what was stays a moment, in spectral colours, additive; a white core
    g.fillStyle = "rgba(2,2,5,.22)"; g.fillRect(0, 0, W, H); g.globalCompositeOperation = "lighter";
    for (const p of prims) {
      if (p.k === "dot") { const vx = p.vx ?? p.x, vy = p.vy ?? p.y, l = (0.05 + Math.hypot(vx, vy) * 0.12 + s.kick * 0.1) * U, a = Math.atan2(vy, vx), x0 = X(p.x), y0 = Y(p.y);
        for (let q = 0; q < 3; q++) { g.strokeStyle = pal.c[(p.c + q) % 6]; g.lineWidth = Math.max(1, p.r * U * 0.8); g.beginPath(); g.moveTo(x0 - Math.cos(a) * l * q / 3, y0 - Math.sin(a) * l * q / 3); g.lineTo(x0 - Math.cos(a) * l * (q + 0.8) / 3, y0 - Math.sin(a) * l * (q + 0.8) / 3); g.stroke(); } }
      else if (p.k === "fill") { g.globalAlpha = 0.5; lay(g, [{ ...p, k: "line", closed: true }], X, Y, (i) => pal.c[i % 6], 1); g.globalAlpha = 1; }
      else lay(g, [p], X, Y, (i) => pal.c[i % 6], 1);
    }
    const cr = S * (0.06 + s.kick * 0.08 + mood * 0.05), cg = g.createRadialGradient(cx, cy, 0, cx, cy, cr); cg.addColorStop(0, "#ffffff"); cg.addColorStop(0.3, "rgba(255,240,220,.7)"); cg.addColorStop(1, "rgba(0,0,0,0)"); g.fillStyle = cg; g.fillRect(cx - cr, cy - cr, cr * 2, cr * 2);
    g.globalCompositeOperation = "source-over";
  } else if (F === "hud") {                                          // a vector screen in its frame, glowing, numbers running
    fill(g, pal.bg); const m = S * 0.04, side = Math.min(W * 0.2, S * 0.4), X1 = W - m - side;
    g.strokeStyle = "#2a5cff"; g.lineWidth = LW; g.strokeRect(m, m, W - 2 * m, H - 2 * m); g.strokeRect(X1, m, side, H - 2 * m); g.strokeRect(m, m, X1 - m, S * 0.07);
    g.fillStyle = "#6a9cff"; g.font = `700 ${Math.max(9, S * 0.034)}px ui-monospace, monospace`; g.textBaseline = "middle"; g.fillText(["APPROACH PARK ORBIT", "ATTITUDE CORRECTION", "SIGNAL: JIANT EYES"][Math.floor(t / 8) % 3], m * 1.6, m + S * 0.035);
    g.font = `${Math.max(8, S * 0.024)}px ui-monospace, monospace`;
    ["TRACK 1", "TRACK 2", "TRACK 3", "TRACK 4", "TRACK 5", "TRACK 6", "MOOD", "AUTOCOUNT"].forEach((tx, i) => { const y = m + S * 0.04 + i * (H - 2 * m) / 8.4; g.fillText(tx, X1 + m * 0.4, y); g.fillText(i < 6 ? (lv[i] * 99).toFixed(2).padStart(5, "0") : i === 6 ? mood.toFixed(3) : String((t * 10) | 0).padStart(6, "0"), X1 + m * 0.4, y + S * 0.03); });
    g.save(); g.beginPath(); g.rect(m, m + S * 0.07, X1 - m, H - 2 * m - S * 0.07); g.clip();
    const hx = (x) => (m + X1) / 2 + x * U * 0.8, hy = (y) => (m + S * 0.07 + H - m) / 2 + y * U * 0.8;
    g.shadowColor = "#5cffc8"; g.shadowBlur = S * 0.012;
    for (const p of prims) { if (p.dash) g.setLineDash([S * 0.012, S * 0.01]); if (p.k === "fill") lay(g, [{ ...p, k: "line", closed: true }], hx, hy, (i) => pal.c[i % 6], 0.8); else if (p.k === "dot" || p.k === "blob") { g.strokeStyle = pal.c[p.c % 6]; g.lineWidth = LW * 0.8; g.beginPath(); g.arc(hx(p.x), hy(p.y), Math.max(1.5, (p.r ?? p.rx) * U * 0.8), 0, TAU); g.stroke(); } else lay(g, [p], hx, hy, (i) => pal.c[i % 6], 0.8); g.setLineDash([]); }
    g.shadowBlur = 0; g.restore();
  } else if (F === "strata") {                                       // each shape as its own stack, navy at the back to white on top
    fill(g, pal.bg); const n = 12;
    for (const p of prims) {
      if (p.k === "line") continue;
      const R0 = p.R ?? p.r ?? p.ry ?? 0.1, ox = p.cx ?? p.x, oyc = p.cy ?? p.y;
      for (let q = 0; q < n; q++) { const u = q / (n - 1), sc = 1 - u * 0.4, oy = (1 - u) * 0.6 * R0 * (1 + lv[p.c] * 0.5) - 0.2 * R0;
        g.globalAlpha = 0.92; lay(g, [p], (x) => X(ox + (x - ox) * sc), (y) => Y(oyc + (y - oyc) * sc + oy), () => pal.c[q], sc); }
      g.globalAlpha = 1;
    }
  } else if (F === "bloom") {                                        // soft lobes of light: small, blurred, upscaled; a bright line through
    const [L, c, k] = low(Math.max(5, W / 160)); c.fillStyle = pal.bg; c.fillRect(0, 0, L.width, L.height);
    for (const p of prims) {
      const cs = pal.c[p.c % 2];
      if (p.k === "line") { c.globalAlpha = 0.8; lay(c, [p], (x) => X(x) * k, (y) => Y(y) * k, () => cs[2], k * 3, { w: LW * 3 }); c.globalAlpha = 1; continue; }
      const px = X(p.cx ?? p.x) * k, py = Y(p.cy ?? p.y) * k, rx = (p.rx ?? p.R ?? p.r * 2.5) * U * k, ry = (p.ry ?? p.R ?? p.r * 2.5) * U * k;
      c.save(); c.translate(px, py); c.scale(Math.max(1, rx), Math.max(1, ry));
      const gr = c.createRadialGradient(0, 0, 0, 0, 0, 1); gr.addColorStop(0, cs[0]); gr.addColorStop(0.35, cs[1]); gr.addColorStop(0.7, cs[2]); gr.addColorStop(0.92, cs[3]); gr.addColorStop(1, "rgba(42,84,104,0)");
      c.fillStyle = gr; c.beginPath(); c.arc(0, 0, 1, 0, TAU); c.fill(); c.restore();
    }
    g.imageSmoothingQuality = "high"; g.filter = `blur(${Math.max(2, S * 0.01)}px)`; g.drawImage(L, 0, 0, W, H); g.filter = "none";
    g.fillStyle = "#ffd8f0"; g.fillRect(0, cy - LW * 0.5, W, LW); g.fillStyle = "rgba(255,200,240,.3)"; g.fillRect(0, cy - LW * 2, W, LW * 4);
  } else if (F === "register") {                                     // white shapes over their red, blue and yellow, out of register
    fill(g, pal.bg); const off = (0.012 + mood * 0.03 + s.kick * 0.04);
    let k = 0;
    for (const p of prims) {
      k++; const a = hsh(k, 0, 9) * TAU + t * 0.5, o = off * (0.6 + hsh(k, 7, 7));
      for (let q = 0; q < 3; q++) { const dx = Math.cos(a + q * 2.1) * o * (q === 2 ? 0.6 : 1), dy = Math.sin(a + q * 2.1) * o * (q === 2 ? 0.6 : 1); lay(g, [p], (x) => X(x + dx), (y) => Y(y + dy), () => pal.c[q], 1, { w: LW * 2 }); }
      lay(g, [p], X, Y, () => "#fbfbf6", p.k === "line" ? 1 : 0.9, { w: LW * 2 });
    }
  }
}
function star(g, x, y, R, n, inner, rot) { g.beginPath(); for (let i = 0; i <= n * 2; i++) { const a = rot + i / (n * 2) * TAU, rr = i % 2 ? R * inner : R; const px = x + Math.cos(a) * rr, py = y + Math.sin(a) * rr; i ? g.lineTo(px, py) : g.moveTo(px, py); } g.closePath(); }
