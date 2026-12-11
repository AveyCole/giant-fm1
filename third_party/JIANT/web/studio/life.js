// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant)
// JIANT EYES, VIDA: dots and beings that move over the screen as living things, with physics. A shoal of dots (they keep
// apart, swim together, flee the hunters), worms whose bodies are chains of masses pulled by a wandering head, jellies
// that swim by pulsing, cells that eat the food and divide when full, the food drifting. The music feeds them: each
// species listens to its track's level (its speed, its hunger), a kick startles everything away from the centre, a
// snare scatters food. Flat colour on black, short trails, grain.
import { grain } from "./overprint.js";

export const LIFE = ["slife", "slifec"];
const P = { yel: "#ffd21a", red: "#ff3d2e", pink: "#ff8fd8", green: "#17b26a", sky: "#5cc8ff", lilac: "#b9a2ff", cream: "#f2ecdc", orange: "#ff7a3a" };

function make(e) {
  const r = e.r, W = e.W, H = e.H;
  const at = () => ({ x: r() * W, y: r() * H, vx: (r() - 0.5) * 40, vy: (r() - 0.5) * 40 });
  const S = Math.min(W, H);
  const fish = Array.from({ length: 150 }, (_, i) => Object.assign(at(), { c: [P.yel, P.sky, P.cream, P.pink][i % 4], s: 0.8 + r() * 0.8 }));
  const worms = Array.from({ length: 4 }, (_, k) => {
    const h = at(), n = 16 + ((r() * 10) | 0), seg = S * 0.016;
    return { c: [P.red, P.green, P.orange, P.lilac][k], c2: [P.pink, P.yel, P.yel, P.sky][k], heading: r() * 6.28, wander: 0, n, seg, tr: k,
      pts: Array.from({ length: n }, (_, i) => ({ x: h.x - i * seg, y: h.y, px: h.x - i * seg, py: h.y })) };
  });
  const jellies = Array.from({ length: 5 }, (_, k) => Object.assign(at(), { c: [P.pink, P.sky, P.cream, P.lilac, P.orange][k], ang: -Math.PI / 2, ph: r() * 6, R: S * (0.03 + r() * 0.025), tr: (k + 2) % 6, tent: Array.from({ length: 7 }, () => []) }));
  const cells = Array.from({ length: 6 }, (_, k) => Object.assign(at(), { R: S * (0.018 + r() * 0.012), c: [P.green, P.yel, P.red, P.sky, P.pink, P.lilac][k], ph: r() * 6, tr: k, full: 0 }));
  const food = Array.from({ length: 60 }, () => Object.assign(at(), { vx: 0, vy: 0, s: 1 + r() * 1.5 }));
  return { fish, worms, jellies, cells, food, t: 0, kick: 0, trail: null };
}

export function drawLife(e, dt) {
  const s = e.life || (e.life = make(e)), g = e.og, W = e.W, H = e.H, S = Math.min(W, H), lv = e.lv, h = e.ohits | 0; e.ohits = 0;
  const r = e.r, cream = e.scene === "slifec";
  s.t += dt; const t = s.t;
  const mood = (lv[0] + lv[1] + lv[2] + lv[3] + lv[4] + lv[5]) / 6;
  const cx = W / 2, cy = H * (e.ocy ?? 0.5);
  // the music: a kick startles (an impulse away from the centre), a snare scatters food
  if (h & 1) { s.kick = 1; const kick = (p, k) => { const dx = p.x - cx, dy = p.y - cy, d = Math.hypot(dx, dy) + 1, a = r() * 6.283, out = d < S * 0.35 ? 1 : -0.6; p.vx += (dx / d * out + Math.cos(a)) * k * 0.6; p.vy += (dy / d * out + Math.sin(a)) * k * 0.6; };
    s.fish.forEach((f) => kick(f, S * (0.2 + mood * 0.3))); s.jellies.forEach((j) => kick(j, 40)); s.cells.forEach((c) => kick(c, 50)); }
  if (h & 6) { const fx = W * (0.15 + r() * 0.7), fy = H * (0.15 + r() * 0.7); for (let i = 0; i < 8 + ((mood * 14) | 0); i++) { const a = r() * 6.28, v = 40 + r() * 120; s.food.push({ x: fx + Math.cos(a) * S * 0.03, y: fy + Math.sin(a) * S * 0.03, vx: Math.cos(a) * v, vy: Math.sin(a) * v, s: 1 + r() * 1.5 }); } }
  if (s.food.length > 160) s.food.splice(0, s.food.length - 160);
  if (s.food.length < 25 && r() < dt * 2) s.food.push({ x: r() * W, y: r() * H, vx: 0, vy: 0, s: 1 + r() * 1.5 });
  const wrap = (p, m = 20) => { if (p.x < -m) p.x += W + 2 * m; if (p.x > W + m) p.x -= W + 2 * m; if (p.y < -m) p.y += H + 2 * m; if (p.y > H + m) p.y -= H + 2 * m; };
  const walls = (p, m, k) => { if (p.x < m) p.vx += k; if (p.x > W - m) p.vx -= k; if (p.y < m) p.vy += k; if (p.y > H - m) p.vy -= k; };
  const hunters = s.worms.map((w) => w.pts[0]);

  // ---- the shoal: separation, alignment, cohesion (on a coarse grid), fleeing the worms' heads
  const cell = S * 0.08, grid = new Map(), key = (x, y) => ((x / cell) | 0) + "," + ((y / cell) | 0);
  for (const f of s.fish) { const k = key(f.x, f.y); (grid.get(k) || grid.set(k, []).get(k)).push(f); }
  const spd = S * (0.12 + lv[0] * 0.35 + s.kick * 0.3);
  for (const f of s.fish) {
    let ax = 0, ay = 0, n = 0, sx = 0, sy = 0, mx = 0, my = 0; const gx = (f.x / cell) | 0, gy = (f.y / cell) | 0;
    for (let i = -1; i <= 1; i++) for (let j = -1; j <= 1; j++) for (const o of grid.get(gx + i + "," + (gy + j)) || []) {
      if (o === f) continue; const dx = o.x - f.x, dy = o.y - f.y, d2 = dx * dx + dy * dy; if (d2 > cell * cell) continue;
      n++; ax += o.vx; ay += o.vy; mx += o.x; my += o.y; if (d2 < (S * 0.018) ** 2) { sx -= dx / (d2 + 1) * S * 0.6; sy -= dy / (d2 + 1) * S * 0.6; }
    }
    if (n) { f.vx += ((ax / n - f.vx) * 1.2 + (mx / n - f.x) * 0.8 + sx) * dt; f.vy += ((ay / n - f.vy) * 1.2 + (my / n - f.y) * 0.8 + sy) * dt; }
    for (const hh of hunters) { const dx = f.x - hh.x, dy = f.y - hh.y, d2 = dx * dx + dy * dy; if (d2 < (S * 0.14) ** 2) { f.vx += dx / Math.sqrt(d2 + 1) * S * 3 * dt; f.vy += dy / Math.sqrt(d2 + 1) * S * 3 * dt; } }
    f.vx += Math.sin(t * 0.5 + f.y * 0.01) * S * 0.08 * dt; f.vy += Math.cos(t * 0.4 + f.x * 0.01) * S * 0.08 * dt;   // a slow current
    const v = Math.hypot(f.vx, f.vy) + 1e-6, k = Math.min(1, spd / v) * 0.1 + 0.9; if (v > spd) { f.vx *= k; f.vy *= k; }
    if (v < spd * 0.4) { f.vx *= 1.02; f.vy *= 1.02; }
    walls(f, S * 0.06, S * 2.5 * dt); f.vx *= Math.pow(0.7, dt); f.vy *= Math.pow(0.7, dt);
    f.x += f.vx * dt; f.y += f.vy * dt; wrap(f);
  }
  // ---- the worms: a wandering head (toward the nearest food when hungry), the body a verlet chain
  for (const w of s.worms) {
    const hd = w.pts[0]; let tx = null, best = (S * 0.3) ** 2;
    for (const f of s.food) { const d2 = (f.x - hd.x) ** 2 + (f.y - hd.y) ** 2; if (d2 < best) { best = d2; tx = f; } }
    w.wander += (r() - 0.5) * 6 * dt;
    let want = w.heading + w.wander * dt * 4; if (tx) { const a = Math.atan2(tx.y - hd.y, tx.x - hd.x); let da = ((a - w.heading + Math.PI * 3) % (Math.PI * 2)) - Math.PI; want = w.heading + da * 0.08; }
    w.heading = want + Math.sin(t * 3 + w.tr) * 0.03;
    const sp = S * (0.08 + lv[w.tr] * 0.35 + s.kick * 0.2);
    const nx = hd.x + Math.cos(w.heading) * sp * dt, ny = hd.y + Math.sin(w.heading) * sp * dt; hd.px = hd.x; hd.py = hd.y; hd.x = nx; hd.y = ny;
    if (hd.x < 0 || hd.x > W) w.heading = Math.PI - w.heading; if (hd.y < 0 || hd.y > H) w.heading = -w.heading;
    hd.x = Math.max(0, Math.min(W, hd.x)); hd.y = Math.max(0, Math.min(H, hd.y));
    for (let i = 1; i < w.n; i++) { const p = w.pts[i], vx = (p.x - p.px) * 0.9, vy = (p.y - p.py) * 0.9; p.px = p.x; p.py = p.y; p.x += vx; p.y += vy; }
    for (let it = 0; it < 3; it++) for (let i = 1; i < w.n; i++) { const a = w.pts[i - 1], b = w.pts[i], dx = b.x - a.x, dy = b.y - a.y, d = Math.hypot(dx, dy) || 1, k = (d - w.seg) / d; b.x -= dx * k; b.y -= dy * k; }
    s.food = s.food.filter((f) => (f.x - hd.x) ** 2 + (f.y - hd.y) ** 2 > (S * 0.02) ** 2);
  }
  // ---- the jellies: a pulse pushes them along their heading; they drift and turn slowly
  for (const j of s.jellies) {
    j.ph += dt * (1.6 + lv[j.tr] * 4); const pulse = Math.max(0, Math.sin(j.ph)); j.ang += Math.sin(t * 0.3 + j.R) * 0.4 * dt;
    if (j.x < S * 0.1) j.ang = 0; if (j.x > W - S * 0.1) j.ang = Math.PI; if (j.y < S * 0.1) j.ang = Math.PI / 2; if (j.y > H - S * 0.1) j.ang = -Math.PI / 2;
    const thrust = pulse ** 3 * S * 1.6; j.vx += Math.cos(j.ang) * thrust * dt; j.vy += Math.sin(j.ang) * thrust * dt;
    j.vx *= Math.pow(0.25, dt); j.vy *= Math.pow(0.25, dt); j.x += j.vx * dt; j.y += j.vy * dt; j.pulse = pulse; wrap(j, 60);
    j.tent.forEach((tl, i) => { const base = j.ang + Math.PI, off = (i - 3) * 0.22, bx = j.x + Math.cos(base + off) * j.R * 0.6, by = j.y + Math.sin(base + off) * j.R * 0.6; tl.unshift([bx, by]); if (tl.length > 14) tl.pop(); });
  }
  // ---- the cells: drift, eat the food they touch, divide when full (mitosis), at most twelve
  for (const c of s.cells) {
    c.vx += (r() - 0.5) * S * 0.3 * dt; c.vy += (r() - 0.5) * S * 0.3 * dt; c.vx *= Math.pow(0.4, dt); c.vy *= Math.pow(0.4, dt);
    walls(c, S * 0.1, S * 1.5 * dt); c.x += c.vx * dt; c.y += c.vy * dt; wrap(c, 40); c.ph += dt * (1 + lv[c.tr] * 3);
    const before = s.food.length; s.food = s.food.filter((f) => (f.x - c.x) ** 2 + (f.y - c.y) ** 2 > (c.R * 1.1) ** 2); c.full += (before - s.food.length) * 0.12;
  }
  for (const c of [...s.cells]) if (c.full >= 1 && s.cells.length < 12) { c.full = 0; const a = r() * 6.28, d = { ...c, vx: Math.cos(a) * S * 0.25, vy: Math.sin(a) * S * 0.25, ph: c.ph + 1, split: 1 }; c.vx = -d.vx; c.vy = -d.vy; c.split = 1; s.cells.push(d); }
  if (s.cells.length >= 12 && r() < dt * 0.05) s.cells.shift();   // the oldest goes, now and then
  // soft collisions between the bigger beings
  const bodies = [...s.jellies.map((j) => [j, j.R]), ...s.cells.map((c) => [c, c.R])];
  for (let i = 0; i < bodies.length; i++) for (let k = i + 1; k < bodies.length; k++) { const [a, ra] = bodies[i], [b, rb] = bodies[k], dx = b.x - a.x, dy = b.y - a.y, d = Math.hypot(dx, dy) || 1, m = (ra + rb) * 1.1; if (d < m) { const f = (m - d) / d * 0.5; a.x -= dx * f; a.y -= dy * f; b.x += dx * f; b.y += dy * f; } }
  for (const f of s.food) { f.vx *= Math.pow(0.3, dt); f.vy *= Math.pow(0.3, dt); f.x += f.vx * dt + Math.sin(t + f.y * 0.02) * 4 * dt; f.y += f.vy * dt; wrap(f); }

  // ---- drawing: flat. A clean ground each frame, then dots and waving lines only (no faces, no shading, no trails)
  g.save(); g.globalCompositeOperation = "source-over"; g.globalAlpha = 1;
  g.fillStyle = cream ? "#f2ecdc" : "#070709"; g.fillRect(0, 0, W, H);
  const dot = (x, y, rad, c) => { g.fillStyle = c; g.beginPath(); g.arc(x, y, rad, 0, 6.283); g.fill(); };
  for (const f of s.food) dot(f.x, f.y, f.s * S * 0.0022, cream ? "#111" : "#f2ecdc");
  for (const f of s.fish) dot(f.x, f.y, S * 0.0055 * f.s, cream && f.c === P.cream ? "#1f3cff" : f.c);
  g.lineCap = "round"; g.lineJoin = "round";
  for (const w of s.worms) {                                   // the worm: one line through its body, waving along it
    g.strokeStyle = w.c; g.lineWidth = S * 0.011 * (1 + lv[w.tr] * 0.4); g.beginPath();
    for (let i = 0; i < w.n; i++) {
      const p = w.pts[i], q = w.pts[Math.min(w.n - 1, i + 1)], a = Math.atan2(q.y - p.y, q.x - p.x) + Math.PI / 2, amp = S * 0.012 * Math.sin((i / w.n) * Math.PI) * (1 + lv[w.tr]);
      const x = p.x + Math.cos(a) * Math.sin(i * 0.9 - t * 7) * amp, y = p.y + Math.sin(a) * Math.sin(i * 0.9 - t * 7) * amp; i ? g.lineTo(x, y) : g.moveTo(x, y);
    }
    g.stroke();
  }
  for (const j of s.jellies) {                                  // the swimmers: a short waving line along their heading, its wave from the pulse
    g.strokeStyle = cream && j.c === P.cream ? "#1f3cff" : j.c; g.lineWidth = Math.max(2, S * 0.006); g.beginPath();
    const len = j.R * 3.2, n = 22, ca = Math.cos(j.ang), sa = Math.sin(j.ang);
    for (let i = 0; i <= n; i++) { const u = i / n, along = (0.5 - u) * len, side = Math.sin(u * 9 - j.ph * 3) * j.R * (0.25 + j.pulse * 0.45) * u;
      const x = j.x + ca * along - sa * side, y = j.y + sa * along + ca * side; i ? g.lineTo(x, y) : g.moveTo(x, y); }
    g.stroke();
  }
  for (const c of s.cells) {                                    // the cells: plain dots, a little bigger when full; two when they divide
    c.split = (c.split || 0) * Math.pow(0.02, dt);
    dot(c.x, c.y, c.R * (0.8 + c.full * 0.5) * (1 + lv[c.tr] * 0.25), c.c);
  }
  g.restore();
  s.kick *= Math.pow(0.04, dt);
}
