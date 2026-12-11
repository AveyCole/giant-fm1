// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant)
// JIANT EYES, SPECIMEN: a second set of motion-graphics worlds, from the owner's references: a vector HUD (an old ship's
// descent screen, nested neon squares, a gold wireframe), a sphere of dots split in RGB, a text-mode glitch, a sphere of
// sprinkles, a starburst of light, microorganisms under a dark field (cilia, thermal insides), a thermal double helix,
// spectral bands with their lines, blurred glowing shapes in grain. Full size, on black; the levels and hits drive them.
import { grain } from "./overprint.js";

export const SPECIMEN = ["shud", "schroma", "sglyph", "ssprinkle", "sburst", "scells", "sdna", "sspectrum", "sglow", "sconfetti", "sspeck", "sfield"];
const TR = ["#ffd21a", "#ff3d2e", "#ff8fd8", "#17b26a", "#5cc8ff", "#b9a2ff"];
const THERM = ["#2a0a3a", "#7a1a8a", "#d02a6a", "#ff5a2a", "#ffb21a", "#fff27a", "#ffffff"];
const therm = (v) => THERM[Math.max(0, Math.min(THERM.length - 1, Math.round(v * (THERM.length - 1))))];

function st(e) {
  if (e.sp) return e.sp;
  const r = e.r, sph = (n) => Array.from({ length: n }, (_, i) => { const y = 1 - (i / (n - 1)) * 2, rad = Math.sqrt(1 - y * y), th = i * 2.39996; return [Math.cos(th) * rad, y, Math.sin(th) * rad]; });
  return (e.sp = {
    t: 0, kick: 0, any: 0, rot: 0,
    dots: sph(420), sprk: sph(520).map((p) => ({ p, c: TR[(r() * 6) | 0], len: 0.04 + r() * 0.07, a: r() * 6.28 })),
    glyph: null, gt: 0,
    rays: [], cells: Array.from({ length: 9 }, (_, k) => ({ x: 0.14 + r() * 0.72, y: 0.18 + r() * 0.64, r: 0.05 + r() * 0.07, ph: r() * 6.28, sp: 0.5 + r(), kind: k % 3, tw: (r() - 0.5) * 0.4, vx: (r() - 0.5) * 0.02, vy: (r() - 0.5) * 0.02 })),
    lines: Array.from({ length: 7 }, () => Array.from({ length: 5 }, () => 0.05 + r() * 0.9)),
    low: null,
    conf: null, speck: null, field: null,
    shapes: Array.from({ length: 8 }, (_, k) => ({ x: r(), y: r(), s: 0.12 + r() * 0.16, c: ["#ff4fd8", "#ff5a2a", "#ffe14d", "#3b6cff", "#2ae0d0", "#9d4bff", "#7ae04a", "#ffffff"][k], kind: k % 4, ph: r() * 6.28 })),
  });
}

export function drawSpecimen(e, dt) {
  const s = st(e), g = e.og, W = e.W, H = e.H, S = Math.min(W, H), lv = e.lv, h = e.ohits | 0; e.ohits = 0;
  s.t += dt; if (h & 1) s.kick = 1; if (h) s.any = 1;
  const t = s.t, mood = (lv[0] + lv[1] + lv[2] + lv[3] + lv[4] + lv[5]) / 6, cx = W / 2, cy = H * (e.ocy ?? 0.5);
  s.rot += dt * (0.25 + mood * 0.9 + s.kick * 1.2);
  g.save(); g.globalCompositeOperation = "source-over"; g.globalAlpha = 1; g.fillStyle = "#060608"; g.fillRect(0, 0, W, H);
  const sc = e.scene;

  if (sc === "shud") {                                         // a descent screen: frame, crosses, a wire globe, readouts
    const ink = "#3fb8ff", m = S * 0.04;
    g.strokeStyle = ink; g.lineWidth = Math.max(1.5, S * 0.004); g.strokeRect(m, m, W - 2 * m, H - 2 * m);
    const side = W * 0.22; g.strokeRect(W - m - side, m, side, H - 2 * m);
    for (const [px, py] of [[0.16, 0.25], [0.16, 0.78], [0.62, 0.25], [0.62, 0.78]]) { const L = S * 0.05; g.beginPath(); g.moveTo(W * px - L, H * py); g.lineTo(W * px + L, H * py); g.moveTo(W * px, H * py - L); g.lineTo(W * px, H * py + L); g.stroke(); }
    const gx = W * 0.56, gy = H * 0.55, R = S * (0.42 + lv[0] * 0.05);
    g.save(); g.beginPath(); g.rect(m, m, W - 2 * m - side, H - 2 * m); g.clip();
    g.lineWidth = Math.max(1.2, S * 0.003);
    for (let k = -4; k <= 4; k++) {                             // meridians turning, parallels
      const a = s.rot * 0.4 + k * 0.33, w = Math.cos(a); g.strokeStyle = "#4dffa0"; g.beginPath(); g.ellipse(gx, gy, Math.abs(w) * R, R, 0, 0, 6.283); g.stroke();
      g.strokeStyle = "#e6ff5a"; const yy = gy + (k / 5) * R, rw = Math.sqrt(Math.max(0, 1 - (k / 5) ** 2)) * R; g.beginPath(); g.ellipse(gx, yy, rw, rw * 0.05, 0, 0, 6.283); g.stroke();
    }
    g.strokeStyle = "#ff5a3a"; g.lineWidth = Math.max(1.5, S * 0.004);   // contour lines: the levels
    for (let c = 0; c < 4; c++) { g.beginPath(); for (let i = 0; i <= 40; i++) { const u = i / 40, a = -1.2 + u * 2.4, rr = R * (0.55 + c * 0.1 + lv[c] * 0.12 * Math.sin(u * 9 + t * 2 + c));
        const x = gx - Math.abs(Math.cos(a)) * rr * 0.9, y = gy + Math.sin(a) * rr; i ? g.lineTo(x, y) : g.moveTo(x, y); } g.stroke(); }
    g.restore();
    g.fillStyle = ink; g.font = `700 ${Math.max(10, S * 0.032)}px ui-monospace, monospace`; g.textBaseline = "top";
    g.fillText("DEORBITAL DESCENT", m * 2, m * 1.6);
    const rows = [["TIME", (t * 7.3).toFixed(2)], ["HEADING", `N.${(lv[0] * 99) | 0} E.${(lv[1] * 99) | 0}`], ["GROUND SPEED", (mood * 99).toFixed(2)], ["SYSTEM #", String(1 + ((t / 3) | 0) % 6)], ["COUNT", (3456.94 - t * 3).toFixed(2)]];
    rows.forEach(([a, b], i) => { const y = m * 1.6 + i * (H - 3 * m) / 5; g.fillText(a, W - m - side + m * 0.5, y); g.strokeRect(W - m - side + m * 0.5, y + S * 0.04, side - m, S * 0.045); g.fillText(b, W - m - side + m * 0.8, y + S * 0.048); });
    if (s.any > 0.5) { g.fillStyle = "#ffd21a"; g.fillText("COMMENCE FINAL", W * 0.36, m * 1.6); }
  } else if (sc === "schroma") {                               // a sphere of dots, each split in RGB, pixel blocks
    const R = S * (0.36 + mood * 0.06 + s.kick * 0.04), px = Math.max(3, Math.round(S / 90));
    const pr = s.dots.map(([x, y, z]) => { const a = s.rot, b = s.rot * 0.6; const x1 = x * Math.cos(a) - z * Math.sin(a), z1 = x * Math.sin(a) + z * Math.cos(a); const y1 = y * Math.cos(b) - z1 * Math.sin(b), z2 = y * Math.sin(b) + z1 * Math.cos(b); return [x1, y1, z2]; }).sort((p, q) => p[2] - q[2]);
    g.globalCompositeOperation = "lighter";
    for (const [x, y, z] of pr) {
      const k = (z + 1.4) / 2.4, X = Math.round((cx + x * R) / px) * px, Y = Math.round((cy + y * R) / px) * px, sz = px * (1 + k * 1.6), sp = px * (0.6 + lv[2] * 2.5) * k;
      g.globalAlpha = 0.35 + k * 0.65;
      g.fillStyle = "#ff2020"; g.fillRect(X - sp, Y, sz, sz); g.fillStyle = "#20ff40"; g.fillRect(X, Y, sz, sz); g.fillStyle = "#2040ff"; g.fillRect(X + sp, Y + px * 0.5, sz, sz);
    }
  } else if (sc === "sglyph") {                                 // text-mode glitch: rows of characters in a few colours
    const cw = Math.max(9, Math.round(S / 34)), ch = cw * 1.25, cols = Math.ceil(W / cw), rows = Math.ceil(H / ch);
    s.gt += dt * (2 + mood * 14 + s.kick * 20);
    if (!s.glyph || s.glyph.length !== rows) s.glyph = Array.from({ length: rows }, () => ({ ch: "2", c: 0, off: 0 }));
    const SET = "22222@#░▒▓◘○◙☺♥♦♣♠•◘◙♂♀♪♫☼►◄↕‼¶§▬↨↑↓→←∟↔▲▼/\\|─│┼╬█▄▌▐▀ABCDEFGHJKLMNTXYZ0123456789";
    const PAL = ["#7a3cff", "#ff9a2a", "#c84a2a", "#f2ecdc", "#46e0a8", "#ffffff"];
    while (s.gt > 1) { s.gt -= 1; const rr = s.glyph[(e.r() * rows) | 0]; rr.ch = SET[(e.r() * SET.length) | 0]; rr.c = (e.r() * PAL.length) | 0; rr.off = (e.r() * 8) | 0; rr.bar = e.r() < 0.18; }
    g.font = `700 ${cw * 1.15}px ui-monospace, monospace`; g.textBaseline = "top";
    s.glyph.forEach((rw, j) => {
      if (rw.bar) { g.fillStyle = PAL[rw.c]; g.fillRect(0, j * ch, W, ch); return; }
      g.fillStyle = PAL[rw.c];
      for (let i = 0; i < cols; i++) { const q = (i + rw.off + ((t * (j % 3) * 2) | 0)) % 7; g.fillText(q < 5 ? rw.ch : SET[(i * 7 + j) % SET.length], i * cw, j * ch); }
    });
  } else if (sc === "ssprinkle") {                              // a sphere of sprinkles; a hit throws it open
    const R = S * (0.38 + s.kick * 0.14 + mood * 0.04), lw = Math.max(3, S * 0.012);
    g.lineCap = "round"; g.lineWidth = lw;
    const a = s.rot * 0.7, b = Math.sin(t * 0.3) * 0.5;
    const pr = s.sprk.map((d) => { const [x, y, z] = d.p, x1 = x * Math.cos(a) - z * Math.sin(a), z1 = x * Math.sin(a) + z * Math.cos(a), y1 = y * Math.cos(b) - z1 * Math.sin(b), z2 = y * Math.sin(b) + z1 * Math.cos(b); return [x1, y1, z2, d]; }).sort((p, q) => p[2] - q[2]);
    for (const [x, y, z, d] of pr) {
      const k = (z + 1.3) / 2.3, X = cx + x * R, Y = cy + y * R, L = S * d.len * (0.5 + k * 0.6), an = d.a + t * 0.3;
      g.globalAlpha = 0.25 + k * 0.75; g.strokeStyle = d.c; g.beginPath(); g.moveTo(X - Math.cos(an) * L / 2, Y - Math.sin(an) * L / 2); g.lineTo(X + Math.cos(an) * L / 2, Y + Math.sin(an) * L / 2); g.stroke();
    }
  } else if (sc === "sburst") {                                 // a starburst: streaks of light from a centre, born on the hits
    const n = h ? 40 + ((mood * 60) | 0) : (mood > 0.2 ? 2 : 0);
    for (let i = 0; i < n; i++) s.rays.push({ a: e.r() * 6.283, d: 0.02, v: 0.3 + e.r() * 1.2, w: 1 + e.r() * 3, c: ["#ffffff", "#ffd21a", "#ff5a3a", "#5cc8ff", "#ff8fd8"][(e.r() * 5) | 0] });
    s.rays = s.rays.filter((r) => r.d < 1.4).slice(-500);
    g.globalCompositeOperation = "source-over"; g.lineCap = "round";
    for (const r of s.rays) {
      r.d += r.v * dt * (0.6 + r.d * 1.6);
      const r0 = r.d * S * 0.75, r1 = r0 * (1.08 + r.d * 0.5);
      g.strokeStyle = r.c; g.lineWidth = r.w * (0.6 + r.d * 1.4);   // flat: one colour, no fade
      g.beginPath(); g.moveTo(cx + Math.cos(r.a) * r0, cy + Math.sin(r.a) * r0); g.lineTo(cx + Math.cos(r.a) * r1, cy + Math.sin(r.a) * r1); g.stroke();
    }
    
  } else if (sc === "scells") {                                 // microorganisms: thermal insides, cilia that beat with the levels
    for (const c of s.cells) {
      c.x += c.vx * dt + Math.sin(t * 0.3 + c.ph) * 0.0006; c.y += c.vy * dt + Math.cos(t * 0.27 + c.ph) * 0.0006;
      if (c.x < 0.14 || c.x > 0.86) c.vx = -Math.sign(c.x - 0.5) * Math.abs(c.vx); if (c.y < 0.18 || c.y > 0.82) c.vy = -Math.sign(c.y - 0.5) * Math.abs(c.vy);
      const X = c.x * W, Y = c.y * H, R = c.r * S * (1 + lv[c.kind * 2] * 0.35 + s.kick * 0.08), n = 46;
      const pt = (u, k = 1) => { const a = u * 6.283 + c.tw * t, w = 1 + 0.12 * Math.sin(a * 3 + t * c.sp + c.ph) + (c.kind === 1 ? 0.3 * Math.cos(a * 2) : 0); return [X + Math.cos(a) * R * w * k * 1.25, Y + Math.sin(a) * R * w * k * 0.85]; };
      g.strokeStyle = ["#7a8cff", "#ff8a5a", "#ffd25a"][c.kind]; g.lineWidth = Math.max(1.5, S * 0.004); g.lineCap = "round";
      for (let i = 0; i < n; i++) { const u = i / n, [x0, y0] = pt(u, 1), [x1, y1] = pt(u + Math.sin(t * 4 * c.sp + i) * 0.01, 1.3 + 0.15 * Math.sin(t * 6 + i * 1.7) + lv[c.kind] * 0.3); g.beginPath(); g.moveTo(x0, y0); g.lineTo(x1, y1); g.stroke(); }
      g.save(); g.beginPath(); for (let i = 0; i <= n; i++) { const [x, y] = pt(i / n); i ? g.lineTo(x, y) : g.moveTo(x, y); } g.closePath(); g.clip();
      for (let k = 0; k <= 6; k++) { g.fillStyle = therm(Math.min(1, k / 6 * (0.75 + lv[c.kind * 2] * 0.5))); const rr = R * 1.5 * (1 - k / 7.5) * (1 + 0.15 * Math.sin(t * 2 + k + c.ph)); g.beginPath(); g.ellipse(X + Math.sin(t + k) * R * 0.25 * (k / 6), Y + Math.cos(t * 0.8 + k) * R * 0.15, rr * 1.2, rr * 0.8, 0, 0, 6.283); g.fill(); }
      g.restore();
    }
    g.fillStyle = "rgba(242,236,220,.75)"; g.font = `italic ${Math.max(10, S * 0.026)}px Georgia, serif`;
    s.cells.forEach((c, i) => g.fillText(`Fig. ${i + 1}.`, c.x * W - c.r * S * 1.3, c.y * H - c.r * S * 1.2));
  } else if (sc === "sconfetti") {                              // a swarm of flat dots on green, a figure dense in the middle
    g.fillStyle = "#1c9a3e"; g.fillRect(0, 0, W, H);
    const P = ["#1d1a4a", "#ff5a3a", "#1ec8e8", "#f2b21a", "#8a2ab0", "#ffffff", "#1d1a4a", "#ff5a3a"];
    if (!s.conf) s.conf = Array.from({ length: 700 }, () => newDot(e, true));
    const fx = cx + Math.sin(t * 0.4) * W * 0.06, fy = cy + Math.sin(t * 0.7) * H * 0.03;
    if (h) for (const d of s.conf) d.b += (0.04 + mood * 0.12) * (1 - d.hr) * (0.5 + e.r());
    for (const d of s.conf) {
      d.b *= Math.pow(0.08, dt); d.a += d.va * dt; d.r = d.hr * (1 + 0.06 * Math.sin(t * 1.3 + d.a * 3)) + d.b;
      const tall = 1.7 - d.r * 0.9, x = fx + Math.cos(d.a) * d.r * S * 0.9, y = fy + Math.sin(d.a) * d.r * S * 0.9 * tall;
      const rad = S * (0.006 + d.s * 0.016) * (1.25 - d.r * 0.5) * (1 + lv[d.c % 6] * 0.35);
      g.fillStyle = P[d.c]; g.beginPath(); g.arc(x, y, rad, 0, 6.283); g.fill();
    }
  } else if (sc === "sspeck") {                                 // a dark window of speckles over red, cobalt bands sweeping by
    g.fillStyle = "#ff4a32"; g.fillRect(0, 0, W, H);
    g.strokeStyle = "#2a2a86"; g.lineCap = "round";
    for (let b = 0; b < 3; b++) { g.lineWidth = S * (0.09 + b * 0.025); g.beginPath();
      for (let i = 0; i <= 30; i++) { const u = i / 30, x = -W * 0.1 + u * W * 1.2, y = H * (0.12 + b * 0.38) + Math.sin(u * 3.2 + t * 0.35 + b * 2) * H * 0.22; i ? g.lineTo(x, y) : g.moveTo(x, y); } g.stroke(); }
    const rx = W * 0.14, ry = H * 0.13, rw = W * 0.72, rh = H * 0.74;
    g.fillStyle = "#3a3ab0"; g.fillRect(rx - S * 0.006, ry + S * 0.006, rw, rh);
    g.fillStyle = "#1f1a16"; g.beginPath();
    for (let i = 0; i <= 40; i++) { const u = i / 40, j = Math.sin(i * 7.3 + ((t * 8) | 0)) * S * 0.002; i <= 10 ? g.lineTo(rx + rw * (u * 4) + j, ry + j) : i <= 20 ? g.lineTo(rx + rw + j, ry + rh * ((u - 0.25) * 4)) : i <= 30 ? g.lineTo(rx + rw * (1 - (u - 0.5) * 4) + j, ry + rh) : g.lineTo(rx + j, ry + rh * (1 - (u - 0.75) * 4)); }
    g.fill();
    const SP = ["#f2b21a", "#f23a2a", "#1a8a6a", "#4a4ac8", "#ffffff", "#4a4ac8", "#1a8a6a"];
    if (!s.speck) s.speck = Array.from({ length: 520 }, () => ({ x: e.r(), y: e.r(), s: Math.pow(e.r(), 3), c: (e.r() * SP.length) | 0, z: 0.3 + e.r() * 0.7, ph: e.r() * 6.28, el: 0.7 + e.r() * 0.6, rot: e.r() * 3 }));
    if (h) for (let i = 0; i < 18; i++) { const d = s.speck[(e.r() * s.speck.length) | 0]; d.pop = 1; }
    g.save(); g.beginPath(); g.rect(rx, ry, rw, rh); g.clip();
    for (const d of s.speck) {
      const x = rx + ((d.x + t * 0.006 * d.z) % 1) * rw, y = ry + d.y * rh, pop = d.pop || 0; d.pop = pop * Math.pow(0.05, dt);
      const R = S * (0.002 + d.s * 0.016) * (1 + pop * 0.8 + lv[d.c % 6] * 0.3 * d.s) * (0.85 + 0.15 * Math.sin(t * 2 + d.ph));
      g.fillStyle = SP[d.c]; g.beginPath(); g.ellipse(x, y, R, R * d.el, d.rot, 0, 6.283); g.fill();
    }
    g.restore();
    g.fillStyle = "rgba(255,170,60,.35)"; for (let i = 0; i < 260; i++) { const x = (i * 97.13 % 1) * W, y = (i * 61.7 % 1) * H; if (x > rx && x < rx + rw && y > ry && y < ry + rh) continue; g.fillRect(x, y, 2, 1); }
  } else if (sc === "sfield") {                                 // a cosmos of small living things: threads, glows, rings, jellies, anemones
    if (!s.field) s.field = makeField(e);
    const F = s.field;
    g.globalCompositeOperation = "source-over"; g.lineCap = "round";
    for (const th of F.threads) {                               // threads: thin, wavering
      g.strokeStyle = th.c; g.globalAlpha = 0.55; g.lineWidth = Math.max(0.8, S * 0.0018); g.beginPath();
      for (let i = 0; i <= 24; i++) { const u = i / 24, x = (th.x0 + (th.x1 - th.x0) * u) * W + Math.sin(u * th.k + t * th.sp) * S * 0.03, y = (th.y0 + (th.y1 - th.y0) * u) * H + Math.cos(u * th.k * 0.7 + t * th.sp) * S * 0.03; i ? g.lineTo(x, y) : g.moveTo(x, y); }
      g.stroke();
      if (th.curl) { g.beginPath(); for (let i = 0; i <= 40; i++) { const u = i / 40, x = th.x1 * W + u * S * 0.12 + Math.cos(u * 30) * S * 0.008, y = th.y1 * H + Math.sin(u * 30) * S * 0.008; i ? g.lineTo(x, y) : g.moveTo(x, y); } g.stroke(); }
    }
    g.globalAlpha = 1;
    for (const o of F.items) {
      o.x += o.vx * dt; o.y += o.vy * dt; if (o.x < -0.05) o.x = 1.05; if (o.x > 1.05) o.x = -0.05; if (o.y < -0.05) o.y = 1.05; if (o.y > 1.05) o.y = -0.05;
      const X = o.x * W, Y = o.y * H, R = o.r * S * (1 + lv[o.tr] * 0.4 + (o.kind === "glow" ? s.kick * 0.5 : 0)), pul = 1 + 0.12 * Math.sin(t * o.sp + o.ph);
      if (o.kind === "glow") { g.fillStyle = o.c; g.beginPath(); g.arc(X, Y, R, 0, 6.283); g.fill(); }   // flat: a plain dot
      else if (o.kind === "ring") { g.fillStyle = "#e8e4f0"; for (let i = 0; i < 16; i++) { const a = i / 16 * 6.283 + t * 0.2; g.beginPath(); g.arc(X + Math.cos(a) * R, Y + Math.sin(a) * R, Math.max(0.8, S * 0.0022), 0, 6.283); g.fill(); } }
      else if (o.kind === "spiral") { g.strokeStyle = "#e8e4f0"; g.lineWidth = Math.max(0.8, S * 0.0018); g.beginPath(); for (let i = 0; i <= 60; i++) { const u = i / 60, a = u * 14 + t * 0.6, rr = u * R; i ? g.lineTo(X + Math.cos(a) * rr, Y + Math.sin(a) * rr) : g.moveTo(X, Y); } g.stroke(); }
      else if (o.kind === "jelly") {                            // a dome and its tentacles, pulsing
        g.fillStyle = o.c; g.beginPath(); g.ellipse(X, Y, R * pul, R * 0.7 / pul, 0, Math.PI, 0); g.fill();
        g.strokeStyle = o.c2; g.lineWidth = Math.max(0.8, S * 0.002);
        for (let i = 0; i < 9; i++) { const bx = X - R * pul + (i / 8) * R * 2 * pul; g.beginPath(); g.moveTo(bx, Y); for (let k = 1; k <= 6; k++) g.lineTo(bx + Math.sin(t * 3 + i + k) * R * 0.15, Y + k * R * 0.22 * (1 + lv[o.tr] * 0.5)); g.stroke(); }
      } else if (o.kind === "anem") {                           // an anemone: thin petals round a heart
        g.strokeStyle = o.c; g.lineWidth = Math.max(0.8, S * 0.0018); const n = 28;
        for (let i = 0; i < n; i++) { const a = i / n * 6.283 + Math.sin(t * 0.8 + o.ph) * 0.1, L = R * (0.9 + 0.25 * Math.sin(t * o.sp + i)); g.beginPath(); g.moveTo(X, Y); g.quadraticCurveTo(X + Math.cos(a + 0.3) * L * 0.6, Y + Math.sin(a + 0.3) * L * 0.6, X + Math.cos(a) * L, Y + Math.sin(a) * L); g.stroke(); }
        g.fillStyle = o.c2; g.beginPath(); g.arc(X, Y, R * 0.18, 0, 6.283); g.fill();
      } else if (o.kind === "orb") { g.fillStyle = o.c; g.beginPath(); g.arc(X, Y, R, 0, 6.283); g.fill(); g.fillStyle = o.c2; g.beginPath(); g.arc(X, Y, R * 0.55, 0, 6.283); g.fill(); }
      else if (o.kind === "bead") { g.fillStyle = o.c; for (let i = 0; i < 7; i++) { g.globalAlpha = 0.7 - i * 0.08; g.beginPath(); g.arc(X + i * R * 0.25, Y + i * R * 1.6, R * 0.55, 0, 6.283); g.fill(); } g.globalAlpha = 1; }
      else { g.fillStyle = o.c; g.beginPath(); g.arc(X, Y, R * 0.5, 0, 6.283); g.fill(); g.fillStyle = o.c2; g.beginPath(); g.arc(X + R * 0.6, Y - R * 0.2, R * 0.35, 0, 6.283); g.fill(); }
    }
    g.fillStyle = "rgba(255,255,255,.75)"; for (const d of F.dust) { const tw = 0.5 + 0.5 * Math.sin(t * d.sp + d.ph); g.globalAlpha = tw; g.fillRect(d.x * W, d.y * H, d.s, d.s); } g.globalAlpha = 1;
  } else if (sc === "sdna") {                                   // a double helix of thermal blobs, turning
    const n = 26, x0 = cx, span = H * 1.1;
    g.fillStyle = "rgba(140,30,140,.55)"; for (let i = 0; i < n; i++) { const y = (i / n) * span - H * 0.05, ph = s.rot * 2 + i * 0.5; g.beginPath(); g.ellipse(x0, y, Math.abs(Math.cos(ph)) * S * 0.22, S * 0.035, 0, 0, 6.283); g.fill(); }
    const blobs = [];
    for (let i = 0; i < n; i++) for (const side of [0, 1]) { const ph = s.rot * 2 + i * 0.5 + side * Math.PI, y = (i / n) * span - H * 0.05; blobs.push([x0 + Math.sin(ph) * S * 0.22, y, Math.cos(ph), i]); }
    blobs.sort((a, b) => a[2] - b[2]);
    for (const [x, y, z, i] of blobs) {
      const R = S * (0.03 + (z + 1) * 0.012 + lv[i % 6] * 0.02);
      for (let k = 0; k < 4; k++) { g.fillStyle = ["#2a0a2a", "#7ae04a", "#ffe14d", "#ff4a2a"][k]; g.beginPath(); g.arc(x, y, R * (1.25 - k * 0.22), 0, 6.283); g.fill(); }
      if (i % 3 === 0) for (let k = 0; k < 3; k++) { const a = k * 2.09 + t; g.fillStyle = "#ff4a2a"; g.beginPath(); g.arc(x + Math.cos(a) * R * 0.9, y + Math.sin(a) * R * 0.9, R * 0.55, 0, 6.283); g.fill(); }
    }
  } else if (sc === "sspectrum") {                              // spectral bands; their dark lines are the tracks, bright on the hits
    const m = S * 0.06, bh = (H - 2 * m) / 7.6;
    s.lines.forEach((ls, j) => {
      const y = m + j * bh * 1.08, x0 = m + (j === 2 ? (W - 2 * m) * 0.25 : 0), w = W - m - x0;
      ["#2a3a8a", "#2a7a9a", "#5ab06a", "#e0d24a", "#ff9a2a", "#c8301a"].forEach((c, i) => { g.fillStyle = c; g.fillRect(x0 + w * i / 6, y, w / 6 + 1, bh * 0.82); });   // flat steps, no gradient
      ls.forEach((p, i) => { const lx = x0 + p * w, lw = 1 + lv[i] * 5; g.fillStyle = j >= 4 && s.any > 0.3 && i === (j % 5) ? "#fff27a" : "rgba(0,0,0,.85)"; g.fillRect(lx - lw / 2, y, lw, bh * 0.82); });
      ls.forEach((p, i) => { ls[i] = (p + dt * 0.01 * (i - 2) * (1 + mood * 4) + 1) % 1; });
      g.fillStyle = "#f2ecdc"; g.font = `700 ${Math.max(10, bh * 0.35)}px Georgia, serif`; g.textBaseline = "middle"; g.fillText("ABCDEFG"[j], m * 0.3, y + bh * 0.41);
    });
  } else {                                                      // sglow: blurred glowing shapes (drawn small, scaled up), grain
    if (!s.low) { s.low = document.createElement("canvas"); s.low.width = 128; s.low.height = Math.round(128 * H / W) || 72; }
    const l = s.low, lg = l.getContext("2d"), LW = l.width, LH = l.height, LS = Math.min(LW, LH);
    lg.globalCompositeOperation = "source-over"; lg.fillStyle = "#0a0a0d"; lg.fillRect(0, 0, LW, LH); lg.globalCompositeOperation = "lighter";
    s.shapes.forEach((sh, k) => {
      const x = (sh.x + Math.sin(t * 0.13 + sh.ph) * 0.08) * LW, y = (sh.y + Math.cos(t * 0.11 + sh.ph) * 0.08) * LH, R = sh.s * LS * (1 + lv[k % 6] * 0.6 + s.kick * 0.15);
      lg.fillStyle = sh.c; lg.globalAlpha = 0.85; lg.beginPath();
      if (sh.kind === 0) lg.arc(x, y, R, 0, 6.283);
      else { const pts = sh.kind === 1 ? 4 : sh.kind === 2 ? 8 : 12, inner = sh.kind === 3 ? 0.55 : 0.25; for (let i = 0; i <= pts * 2; i++) { const a = (i / (pts * 2)) * 6.283 + t * 0.1 * (k % 2 ? 1 : -1), rr = i % 2 ? R * inner : R * 1.3; i ? lg.lineTo(x + Math.cos(a) * rr, y + Math.sin(a) * rr) : lg.moveTo(x + Math.cos(a) * rr, y + Math.sin(a) * rr); } }
      lg.fill();
    });
    g.imageSmoothingEnabled = true; g.imageSmoothingQuality = "high"; g.drawImage(l, 0, 0, W, H);
    g.strokeStyle = "rgba(242,236,220,.85)"; g.lineWidth = Math.max(1, S * 0.003); g.beginPath(); g.arc(W * 0.42, H * 0.34, S * 0.12, -1.2, 1.4); g.stroke();
    g.fillStyle = "#f2ecdc"; g.font = `${Math.max(10, S * 0.03)}px ui-monospace, monospace`; g.fillText("listening", W * 0.07, H * 0.12); g.fillText(mood > 0.5 ? "louder" : "softer", W * 0.62, H * 0.78);
  }
  g.globalCompositeOperation = "source-over"; g.globalAlpha = 1;
  g.restore();
  s.kick *= Math.pow(0.03, dt); s.any *= Math.pow(0.05, dt);
}

function newDot(e, init) {
  const r = e.r, hr = r() < 0.65 ? Math.pow(r(), 1.4) * 0.22 : 0.2 + r() * 0.55;
  return { hr, r: hr, b: 0, a: r() * 6.283, va: (r() - 0.5) * 0.25, s: r(), c: (r() * 8) | 0 };
}
function makeField(e) {
  const r = e.r, pick = (a) => a[(r() * a.length) | 0];
  const items = [];
  const add = (kind, n, f) => { for (let i = 0; i < n; i++) items.push(Object.assign({ kind, x: r(), y: r(), vx: (r() - 0.5) * 0.006, vy: (r() - 0.5) * 0.006, ph: r() * 6.28, sp: 0.6 + r() * 1.6, tr: (r() * 6) | 0 }, f())); };
  add("glow", 9, () => ({ r: 0.008 + r() * 0.02, c: pick(["#ffffff", "#ffb03a", "#ff5a6a", "#b9a2ff", "#7ae0ff", "#ffe14d"]) }));
  add("ring", 5, () => ({ r: 0.015 + r() * 0.02 }));
  add("spiral", 4, () => ({ r: 0.012 + r() * 0.015 }));
  add("jelly", 9, () => ({ r: 0.012 + r() * 0.025, c: pick(["#ff4a6a", "#ff8a3a", "#7ad0ff", "#ff9ad8", "#f2ecdc"]), c2: pick(["#9ae05a", "#ffd25a", "#7ad0ff", "#ffffff"]) }));
  add("anem", 7, () => ({ r: 0.02 + r() * 0.03, c: pick(["#ff5a8a", "#7ad0ff", "#f2ecdc", "#ff8a3a", "#b9e05a"]), c2: pick(["#ffd25a", "#ffffff", "#ff4a4a"]) }));
  add("orb", 10, () => ({ r: 0.006 + r() * 0.012, c: pick(["#ff5a3a", "#9d6bff", "#4ae0a0", "#ffd21a", "#ff8fd8"]), c2: pick(["#ffd21a", "#ffffff", "#2a0a3a", "#ff3d2e"]) }));
  add("bead", 3, () => ({ r: 0.01 + r() * 0.008, c: pick(["#8a8ad8", "#b9a2ff"]) }));
  add("bug", 34, () => ({ r: 0.004 + r() * 0.006, c: pick(["#ff3d2e", "#ffd21a", "#5cc8ff", "#ffffff", "#ff8fd8", "#7ae04a"]), c2: pick(["#ff8a3a", "#ffffff", "#1f3cff", "#17b26a"]) }));
  const threads = Array.from({ length: 16 }, () => ({ x0: r(), y0: r(), x1: r(), y1: r(), k: 3 + r() * 9, sp: 0.2 + r() * 0.5, c: pick(["#b0a040", "#d8c860", "#e8e4f0", "#c89040", "#8aa040"]), curl: r() < 0.3 }));
  const dust = Array.from({ length: 260 }, () => ({ x: r(), y: r(), s: 1 + (r() < 0.2 ? 1 : 0), ph: r() * 6.28, sp: 1 + r() * 3 }));
  const mist = Array.from({ length: 4 }, () => ({ x: r(), y: r(), r: 0.2 + r() * 0.25 }));
  return { items, threads, dust, mist };
}
