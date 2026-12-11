/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant)
 * (JIANT EAR) NOIR: what the receiver catches, drawn in the page as on the device's screen. Every image is made here
 * (no image files): a grey scene (a face under blinds, a hotel corridor, a city of white planes) put through
 * Floyd-Steinberg to 1 bit, on ONE grid of full square cells that touch (no gaps), then glitched on the same cells:
 * shifted rows, copied blocks, blocks that invert what they cover, a barcode at the foot. A new image comes in line by
 * line (an SSTV sweep, rows broken round the sweep line). Edges dissolve into black. No negatives (Juan: strobes can be dangerous
 * for people with epilepsy): a hit pushes bands of the picture sideways ~90 ms, at most 3 times a second. prefers-reduced-motion:
 * one still image, nothing moves. Usage: <canvas data-noir="face|corridor|city|shots|glitch" data-cell="5"> and
 * NOIR.start() (noir.js, ~10 KB, no libraries). */
(function () {
  "use strict";
  const RM = matchMedia("(prefers-reduced-motion: reduce)");
  const clamp = (x, a = 0, b = 1) => (x < a ? a : x > b ? b : x);
  const sst = (a, b, x) => { const t = clamp((x - a) / (b - a)); return t * t * (3 - 2 * t); };
  const fract = (x) => x - Math.floor(x);
  function rng(seed) { let s = (seed * 2654435761) >>> 0 || 1;
    return () => { s ^= s << 13; s >>>= 0; s ^= s >>> 17; s ^= s << 5; s >>>= 0; return s / 4294967296; }; }
  const hash = (x, y, s) => fract(Math.sin(x * 127.1 + y * 311.7 + s * 74.7) * 43758.5453);
  function vnoise(x, y, s) { const ix = Math.floor(x), iy = Math.floor(y), fx = x - ix, fy = y - iy,
    ux = fx * fx * (3 - 2 * fx), uy = fy * fy * (3 - 2 * fy),
    a = hash(ix, iy, s), b = hash(ix + 1, iy, s), c = hash(ix, iy + 1, s), d = hash(ix + 1, iy + 1, s);
    return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy; }
  const fbm = (x, y, s) => vnoise(x, y, s) * .55 + vnoise(x * 2.1, y * 2.1, s + 9) * .3 + vnoise(x * 4.3, y * 4.3, s + 3) * .15;

  /* ---- scenes: (W, H, seed, view) -> Float32Array of grey 0..1 ---- */
  // a face in hard side light, venetian-blind stripes across it, a rim on the dark side; view {cx, cy, z} frames a shot
  function face(W, H, seed, view = {}) {
    const r = rng(seed), out = new Float32Array(W * H), A = W / H, z = view.z || 1, cx = view.cx || 0, cy = view.cy || 0;
    const side = r() < .5 ? -1 : 1, rx = .26 + r() * .05, ry = .35 + r() * .04, eyeX = .095 + r() * .02, eyeY = -.04 + r() * .02;
    const hair = -.15 - r() * .07, ang = (r() - .5) * .9, freq = 5.5 + r() * 2.5, mouthW = .06 + r() * .025, glasses = false;
    const L = [side * .62, -.42, .66], ll = Math.hypot(...L); L[0] /= ll; L[1] /= ll; L[2] /= ll;
    const fx0 = view.fx || 0;
    for (let j = 0; j < H; j++) for (let i = 0; i < W; i++) {
      const x = ((i + .5) / W - .5) * A / z + cx + fx0, y = ((j + .5) / H - .5) / z + cy;
      const blind = fract((x * Math.sin(ang) + y * Math.cos(ang)) * freq) < .6 ? 1 : .3;   // the blinds' shadow
      let v = 0;
      const nx = x / (rx * (1 - .3 * sst(.02, .36, y))), ny = y / ry, d = 1 - nx * nx - ny * ny;
      // shoulders and neck, dim, lit at the edge
      const sh = 1 - Math.pow(x / .62, 2) - Math.pow((y - .78) / .36, 2);
      if (sh > 0 && y > .45) v = Math.max(v, (.18 + .5 * sst(.0, .12, -side * x) * (1 - sst(0, .25, sh))) * blind);
      if (Math.abs(x) < .1 && y > .2 && y < .62) v = Math.max(v, (.22 + .45 * clamp(-side * x / .1 + .3)) * blind);
      if (d > 0) {
        const nz = Math.sqrt(d), dot = clamp(nx * L[0] * .9 + ny * L[1] * .9 + nz * L[2]);
        let lum = Math.pow(dot, 1.25) * 1.15 * blind + .05;
        lum += .85 * (1 - sst(0, .09, d)) * sst(.35, .8, -side * nx) * (1 - sst(.02, .2, y));                   // the rim light
        // features
        const ex = Math.abs(x) - eyeX, ey = y - eyeY;
        const sock = Math.pow(ex / .075, 2) + Math.pow(ey / .045, 2);
        if (sock < 1) lum *= .25 + .75 * sst(.3, 1, sock);
        const eye = Math.pow(ex / .035, 2) + Math.pow(ey / .018, 2);
        if (eye < 1) lum = Math.max(lum * .3, (Math.hypot(ex + .008 * side, ey + .006) < .009) ? 1 : .05);
        if (Math.abs(y - (eyeY - .055 + .01 * Math.abs(x) * 8)) < .008 && Math.abs(x) > .045 && Math.abs(x) < .15) lum *= .35;  // brows
        if (y > eyeY + .03 && y < .11 && side * x > .004 && side * x < .026) lum *= .45;   // the nose ridge, one side lit
        if (Math.pow(x / .045, 2) + Math.pow((y - .125) / .016, 2) < 1) lum *= .2;         // under the nose
        if (Math.abs(y - .2) < .009 && Math.abs(x) < mouthW) lum *= .15;                 // mouth
        if (Math.pow(x / .05, 2) + Math.pow((y - .225) / .02, 2) < 1 && y > .21) lum *= 1.2;
        if (glasses && Math.abs(Math.hypot(ex, ey * 1.3) - .06) < .007) lum = 1;
        if (y > .24 && Math.abs(x) < .12) lum *= 1 - .5 * sst(.24, .34, y);              // the chin's shade
        v = lum;
      }
      // hair: a dark mass over the top, a few lit strands
      const hx = x / (rx * 1.12), hy = (y + .03) / (ry * 1.1), hd = 1 - hx * hx - hy * hy;
      if (hd > 0 && y < hair + .06 * Math.sin(x * 14 + seed)) {
        const st = fbm(x * 70, y * 9, seed);
        v = (st > .5 ? .95 : .1) * sst(-.12, .2, side * x) * blind;
      }
      out[j * W + i] = sst(.1, .6, v);                       // hard tones for one bit: whites go white
    }
    return out;
  }
  // a hotel corridor in one-point perspective: doors, ceiling lights, the light at the end
  function corridor(W, H, seed, view = {}) {
    const r = rng(seed), out = new Float32Array(W * H), A = W / H, t = view.t || 0, vy = -.04, pitch = 2.6 + r() * 1.2;
    for (let j = 0; j < H; j++) for (let i = 0; i < W; i++) {
      const x = ((i + .5) / W - .5) * A * 1.15, y = ((j + .5) / H - .5) * 1.15 - vy;
      const zw = 1 / Math.max(1e-4, Math.abs(x)), zf = y > 0 ? .75 / y : 1e9, zc = y < 0 ? .75 / -y : 1e9;
      let z = Math.min(zw, zf, zc), v;
      const zz = z + t;
      if (z > 30) { v = Math.abs(x) < .033 && Math.abs(y) < .028 ? 1 : 0; out[j * W + i] = v; continue; }  // the end: a white door
      const fall = Math.exp(-z * .11);
      if (z === zw) {                       // walls: doors as dark panels in white frames
        const Y = y * z, u = fract(zz / pitch);
        v = .35 + .25 * Math.sin(Y * 18) * .2;
        if (u > .2 && u < .5 && Y > -.55) v = (u < .23 || u > .47 || Y < -.5) ? .95 : .06;
        if (Math.abs(Y - .75) < .02) v = .9;                    // the skirting
        const lamp = Math.exp(-Math.pow((fract(zz / pitch + .5) - .5) * 4, 2));
        v *= .35 + .9 * lamp;
      } else if (z === zc) {                // ceiling: the lights
        const X = x * z, u = fract(zz / pitch);
        v = (Math.abs(X) < .22 && u < .12) ? 1.2 : .05;
      } else {                              // floor: a diamond carpet
        const X = x * z, P = (Math.floor((X + zz) * 2.2) + Math.floor((X - zz) * 2.2)) & 1;
        const lamp = Math.exp(-Math.pow((fract(zz / pitch) - .06) * 3.2, 2));
        v = (P ? .55 : .14) * (.3 + .9 * lamp);
      }
      out[j * W + i] = sst(.14, .56, v * fall * 1.5);
    }
    return out;
  }
  // the city of white planes: towers in a slow orbit, lit tops, one lit face, the other black
  function city(W, H, seed, view = {}) {
    const c = document.createElement("canvas"); c.width = W; c.height = H;
    const g = c.getContext("2d", { willReadFrequently: true }), r = rng(seed), t = view.t || 0;
    g.fillStyle = "#000"; g.fillRect(0, 0, W, H);
    const s = Math.max(H / 7, W / 26), ox = W / 2 + (t * 6) % (s * 2), oy = H * .55, B = [];
    for (let gy = -18; gy < 18; gy++) for (let gx = -18; gx < 18; gx++) {
      if (r() < .32) continue;
      const w = .55 + r() * .35, d = .55 + r() * .35, h = (.4 + Math.pow(r(), 2.2) * 7) * (1 + .5 * Math.sin(gx * .3 + gy * .2));
      B.push([gx, gy, w, d, h]);
    }
    B.sort((a, b) => (a[0] + a[1]) - (b[0] + b[1]));
    const P = (X, Y, Z) => [ox + (X - Y) * s * .87, oy + (X + Y) * s * .5 - Z * s];
    const quad = (pts, col) => { g.fillStyle = col; g.beginPath(); pts.forEach((p, k) => k ? g.lineTo(...p) : g.moveTo(...p)); g.closePath(); g.fill(); };
    for (const [X, Y, w, d, h] of B) {
      const a = P(X, Y + d, 0), b = P(X + w, Y + d, 0), c2 = P(X + w, Y, 0), a2 = P(X, Y + d, h), b2 = P(X + w, Y + d, h), c3 = P(X + w, Y, h), d3 = P(X, Y, h);
      quad([a, b, b2, a2], "#fff");                 // the lit face
      quad([b, c2, c3, b2], "#000");                // the dark face
      quad([a2, b2, c3, d3], "#9a9a9a");               // the roof
      g.fillStyle = "#000";                            // a few black windows on the lit face
      for (let k = 1; k < h * 2 - 1; k += 2) if (r() < .5) { const p = P(X + w * .3, Y + d, k * .5); g.fillRect(p[0], p[1], Math.max(1, s * .22), Math.max(1, s * .16)); }
    }
    const im = g.getImageData(0, 0, W, H).data, out = new Float32Array(W * H);
    for (let k = 0; k < W * H; k++) out[k] = im[k * 4] / 255;
    return out;
  }
  // a caught fragment: a sample's waveform, hits and their tails, glowing into the black
  function wave(W, H, seed) {
    const r = rng(seed), out = new Float32Array(W * H), hits = [];
    for (let x = 0; x < W; x += 6 + Math.floor(r() * W * .12)) hits.push([x, .4 + r() * .6, 3 + r() * 18]);
    for (let i = 0; i < W; i++) {
      let a = .02;
      for (const [x, h, d] of hits) if (i >= x) a = Math.max(a, h * Math.exp(-(i - x) / d));
      a *= .3 + .7 * hash(i, 3, seed) * (.5 + .5 * vnoise(i * .7, 0, seed));
      for (let j = 0; j < H; j++) { const y = Math.abs((j + .5) / H - .5) * 2, e = y - a;
        out[j * W + i] = e < 0 ? 1 : Math.max(0, .5 - e * 3.2) * (1 - y * .6); }
    }
    return out;
  }
  // a shot of a face as caught: whole, close, the eyes (the surveillance "enhance")
  const SHOTS = [{ z: .95, cy: .1 }, { z: 1.6, cy: .02 }, { z: 2.9, cy: -.04 }];

  /* ---- 1 bit ---- */
  function dither(f, W, H) {
    const e = Float32Array.from(f), bits = new Uint8Array(W * H);
    for (let j = 0; j < H; j++) {
      const rtl = j & 1;
      for (let n = 0; n < W; n++) {
        const i = rtl ? W - 1 - n : n, k = j * W + i, o = e[k] > .5 ? 1 : 0, er = e[k] - o, dx = rtl ? -1 : 1;
        bits[k] = o;
        if (i + dx >= 0 && i + dx < W) e[k + dx] += er * 7 / 16;
        if (j + 1 < H) { if (i - dx >= 0 && i - dx < W) e[k + W - dx] += er * 3 / 16; e[k + W] += er * 5 / 16; if (i + dx >= 0 && i + dx < W) e[k + W + dx] += er / 16; }
      }
    }
    return bits;
  }
  // the edges dissolve into black (in the grey, before the dither, so the fade is made of cells, not greys)
  function bleed(f, W, H, m) {
    for (let j = 0; j < H; j++) for (let i = 0; i < W; i++) {
      const u = i / (W - 1), v = j / (H - 1);
      let k = sst(0, m.l, u) * sst(0, m.r, 1 - u) * sst(0, m.t, v) * sst(0, m.b, 1 - v);
      f[j * W + i] *= k;
    }
    return f;
  }
  /* ---- glitch on the same cells ---- */
  function glitch(bits, W, H, r, amt, foot, gx = 0) {
    const b = Uint8Array.from(bits), X0 = Math.floor(W * gx), WW = W - X0;   // gx: glitch only right of this (text sits left)
    const nRows = Math.round(amt * 6), nCopy = Math.round(amt * 3), nInv = Math.round(amt * 2.2);
    for (let n = 0; n < nRows; n++) {                       // shifted rows
      const y0 = Math.floor(r() * H), h = 1 + Math.floor(r() * r() * 7), dx = Math.round((r() - .5) * WW * .18);
      for (let y = y0; y < Math.min(H, y0 + h); y++) { const row = b.slice(y * W + X0, y * W + W); for (let x = 0; x < WW; x++) b[y * W + X0 + x] = row[((x - dx) % WW + WW) % WW]; }
    }
    for (let n = 0; n < nCopy; n++) {                       // copied blocks
      const w = 2 + Math.floor(r() * WW * .14), h = 2 + Math.floor(r() * H * .1), sx = X0 + Math.floor(r() * (WW - w)), sy = Math.floor(r() * (H - h)),
            tx = Math.round(clamp(sx + (r() - .5) * WW * .3, X0, W - w)), ty = Math.round(clamp(sy + (r() - .5) * H * .25, 0, H - h)), blk = [];   // near where they came from
      for (let y = 0; y < h; y++) blk.push(b.slice((sy + y) * W + sx, (sy + y) * W + sx + w));
      for (let y = 0; y < h; y++) b.set(blk[y], (ty + y) * W + tx);
    }
    for (let n = 0; n < nInv; n++) {                        // blocks that invert what they cover (small: never a flash)
      const w = 2 + Math.floor(r() * WW * .1), h = 1 + Math.floor(r() * H * .07), x0 = X0 + Math.floor(r() * (WW - w)), y0 = Math.floor(r() * (H - h));
      for (let y = y0; y < y0 + h; y++) for (let x = x0; x < x0 + w; x++) b[y * W + x] ^= 1;
    }
    if (foot !== false) {                                             // the barcode at the foot
      const h = Math.max(4, Math.round(H * .07)), y0 = H - h - Math.round(H * .04), x0 = Math.floor(W * ((+foot || .08) + r() * .12)), len = Math.floor(W * (.14 + r() * .1));
      let x = x0;
      while (x < x0 + len && x < W) { const bw = 1 + Math.floor(r() * 3), gap = 1 + Math.floor(r() * 2);
        for (let y = y0; y < y0 + h; y++) for (let k = 0; k < bw && x + k < W; k++) b[y * W + x + k] = 1;
        for (let y = y0; y < y0 + h; y++) for (let k = bw; k < bw + gap && x + k < W; k++) b[y * W + x + k] = 0;
        x += bw + gap; }
    }
    return b;
  }

  /* ---- a picture on the page ---- */
  const SCENES = { face, corridor, city, wave };
  class Plate {
    constructor(cv) {
      this.cv = cv; this.kind = cv.dataset.noir; this.cell = +(cv.dataset.cell || 5); this.seed = +(cv.dataset.seed || 1);
      this.list = (cv.dataset.scenes || this.kind).split(",");
      this.shot = cv.dataset.shot != null ? +cv.dataset.shot : -1;
      this.m = JSON.parse((cv.dataset.bleed || '{"l":.12,"r":.12,"t":.1,"b":.16}').replace(/([:,\[]\s*)\./g, "$10."));
      this.foot = cv.dataset.foot === "0" ? false : +(cv.dataset.foot || .08); this.gx = +(cv.dataset.gx || 0); this.amt = +(cv.dataset.glitch || 1);
      this.g = cv.getContext("2d"); this.n = 0; this.lastNeg = -1e9; this.vis = true;
      this.size(); this.next(true);
    }
    size() {
      const box = this.cv.parentElement.getBoundingClientRect(), c = this.cell;
      this.W = Math.max(8, Math.ceil(box.width / c)); this.H = Math.max(8, Math.ceil((+this.cv.dataset.h ? box.width * +this.cv.dataset.h : box.height) / c));
      if (this.cv.dataset.cols) { this.W = +this.cv.dataset.cols; this.H = +(this.cv.dataset.rows || this.W); }
      this.cv.width = this.W; this.cv.height = this.H;
      if (!this.cv.dataset.cols) { this.cv.style.width = this.W * c + "px"; this.cv.style.height = this.H * c + "px"; }
      this.img = this.g.createImageData(this.W, this.H);
    }
    make(seed) {
      const kind = this.list[this.n % this.list.length], fn = SCENES[kind];
      const view = this.shot >= 0 ? SHOTS[this.shot] : kind === "face" ? { z: +(this.cv.dataset.z || .85), cy: .08, fx: +(this.cv.dataset.fx || 0) } : {};
      return dither(bleed(fn(this.W, this.H, seed, view), this.W, this.H, this.m), this.W, this.H);
    }
    next(first) {
      this.prev = this.cur || new Uint8Array(this.W * this.H);
      this.cur = this.make(this.seed + this.n * 7);
      this.n++; this.sweep = first && RM.matches ? this.H : 0; this.hold = 0;
    }
    frame(now, dt) {
      const W = this.W, H = this.H, r = rng(Math.floor(now / 380) * 31 + this.seed);
      let bits;
      if (this.sweep < H) {                                  // the SSTV sweep
        this.sweep = Math.min(H, this.sweep + dt * H / 2200);
        const sy = Math.floor(this.sweep); bits = new Uint8Array(W * H);
        const rr = rng(Math.floor(now / 60));
        for (let y = 0; y < H; y++) {
          const src = y < sy ? this.cur : this.prev, near = Math.abs(y - sy) < 4, dx = near ? Math.round((rr() - .5) * W * .3) : 0;
          for (let x = 0; x < W; x++) bits[y * W + x] = near && rr() < .15 ? rr() < .5 ? 1 : 0 : src[y * W + ((x - dx) % W + W) % W];
          if (y === sy) for (let x = 0; x < W; x++) if (rr() < .55) bits[y * W + x] = 1;
        }
      } else {
        this.hold += dt;
        const hit = Math.sin(now / 900) > .93 ? 1 : 0;      // the slow pulse: quiet, then a hit of more glitch
        bits = glitch(this.cur, W, H, r, this.amt * (.35 + hit * 1.6), this.foot, this.gx);
        if (hit && now - this.lastNeg > 333) this.lastNeg = now;   // a hit: bands of the picture run sideways (no flash; at most 3 a second)
        if (this.list.length > 1 || this.shot >= 0 || this.cv.dataset.cycle) { if (this.hold > +(this.cv.dataset.hold || 7000)) this.next(); }
      }
      if (now - this.lastNeg < 90) {                         // the hit's shove: ~90 ms of bands pushed to the sides
        const rr = rng(Math.floor(this.lastNeg)), out = new Uint8Array(bits);
        for (let b = 0, nb = 2 + Math.floor(rr() * 4); b < nb; b++) {
          const y0 = Math.floor(rr() * H), h = 1 + Math.floor(rr() * H * .18), dx = Math.round((rr() - .5) * W * .5);
          for (let y = y0; y < Math.min(H, y0 + h); y++) for (let x = 0; x < W; x++) out[y * W + x] = bits[y * W + ((x - dx) % W + W) % W];
        }
        bits = out;
      }
      this.paint(bits, false);
    }
    still() { this.paint(glitch(this.cur, this.W, this.H, rng(this.seed), this.amt * .5, this.foot, this.gx), false); }
    paint(bits, neg) {
      const d = this.img.data;
      for (let k = 0; k < bits.length; k++) { const v = (bits[k] ^ (neg ? 1 : 0)) ? 255 : 0; d[k * 4] = d[k * 4 + 1] = d[k * 4 + 2] = v; d[k * 4 + 3] = 255; }
      this.g.putImageData(this.img, 0, 0);
    }
  }

  const plates = [];
  let last = 0, raf = 0;
  function loop(now) {
    raf = requestAnimationFrame(loop);
    if (now - last < 83) return;                            // ~12 frames a second: stepped, light
    const dt = Math.min(200, now - last); last = now;
    for (const p of plates) if (p.vis) p.frame(now, dt);
    for (const f of NOIR.ticks) f(now, dt);
  }
  const NOIR = {
    RM, rng, dither, face, corridor, city, glitch, ticks: [],
    start(root = document) {
      for (const cv of root.querySelectorAll("canvas[data-noir]")) {
        const p = new Plate(cv); plates.push(p);
        if (RM.matches) p.still();
        if ("IntersectionObserver" in window) new IntersectionObserver((es) => { for (const e of es) p.vis = e.isIntersecting; }).observe(cv);
      }
      let rw = innerWidth;
      addEventListener("resize", () => { if (Math.abs(innerWidth - rw) < 40) return; rw = innerWidth;
        for (const p of plates) { p.size(); p.cur = null; p.n = Math.max(0, p.n - 1); p.next(true); if (RM.matches) p.still(); } });
      const go = () => { cancelAnimationFrame(raf); if (!RM.matches && !document.hidden) raf = requestAnimationFrame(loop); };
      document.addEventListener("visibilitychange", go); RM.addEventListener && RM.addEventListener("change", () => { go(); if (RM.matches) plates.forEach((p) => { p.sweep = p.H; p.still(); }); });
      go();
    },
  };
  window.NOIR = NOIR;
})();
