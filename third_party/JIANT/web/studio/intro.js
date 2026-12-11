// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant)
// JIANT Studio's welcome: as a program opening. In the dark, one cell breathes and divides (JIANT BIO's MITOSIS)
// into the six tracks' balls (JIANT EAR's colours), they turn and rise into a row, the name comes letter by letter in a
// fat round type while a ball hops from letter to letter and ends as the full stop, then what Studio holds, one pill
// at a time. A tap or a key skips it; once per visit; never with reduced motion.

const EAR = ["#ffd21a", "#ff3d2e", "#ff8fd8", "#17b26a", "#5cc8ff", "#b9a2ff"];
const BYTEC = ["#ffd25a", "#ff3b3b", "#ff7a1a", "#e8361c", "#a77bff", "#fff1d0"];
const ease = (x) => (x <= 0 ? 0 : x >= 1 ? 1 : 1 - Math.pow(1 - x, 3));
const back = (x) => { if (x <= 0) return 0; if (x >= 1) return 1; const c = 1.9; return 1 + (c + 1) * Math.pow(x - 1, 3) + c * Math.pow(x - 1, 2); };
const clamp = (x) => Math.max(0, Math.min(1, x));

export function intro({ name = "FM", sub = "", bg = "#000", byte = false, items = [], onDone = () => {} } = {}) {
  const C = byte ? BYTEC : EAR, font = byte ? '"Silkscreen", monospace' : '"Inter EAR", "Arial Black", system-ui, sans-serif';
  const el = document.createElement("div"); el.className = "intro"; el.setAttribute("aria-hidden", "true");
  const cv = document.createElement("canvas"), skip = document.createElement("span"); skip.className = "introskip"; skip.textContent = "›";
  el.append(cv, skip); document.body.append(el);
  const g = cv.getContext("2d"); let W = 0, H = 0, dpr = 1;
  const fit = () => { dpr = Math.min(2, devicePixelRatio || 1); W = innerWidth; H = innerHeight; cv.width = W * dpr; cv.height = H * dpr; };
  fit(); addEventListener("resize", fit);
  const word = ["J", "I", "A", "N", "T", " ", ...name.toUpperCase()];
  const T = { cell: 0, split: 700, ring: 1650, rise: 2050, letters: 2200, hop: 2300, pills: 3200, end: 3200 + items.length * 120 + 900 };
  let t0 = 0, done = false;
  const finish = () => {
    if (done) return; done = true; el.classList.add("out");
    setTimeout(() => { el.remove(); removeEventListener("resize", fit); }, 700); onDone();
  };
  el.addEventListener("pointerdown", finish); addEventListener("keydown", finish, { once: true });

  function frame(now) {
    if (done) return;
    if (!t0) t0 = now; const t = now - t0;
    g.setTransform(dpr, 0, 0, dpr, 0, 0); g.globalCompositeOperation = "source-over";
    g.fillStyle = bg; g.fillRect(0, 0, W, H);
    const S = Math.min(W, H), cx = W / 2, cy = H * 0.42;
    // the type's size: the whole name across ~78% of the narrow side, not more than 120px
    const fs = Math.min(120, (Math.min(W * 0.86, 900)) / (word.length * 0.66));
    g.font = `900 ${fs}px ${font}`;
    const widths = word.map((ch) => (ch === " " ? fs * 0.32 : g.measureText(ch).width + fs * 0.04));
    const total = widths.reduce((a, b) => a + b, 0) + fs * 0.4, x0 = cx - total / 2, baseY = H * 0.5 + fs * 0.3;

    // the cells: 1 → 2 → 4 → 6, a membrane between those still parting
    const ringR = S * 0.16, rise = ease((t - T.rise) / 500), rowY = baseY - fs * 1.35;
    const gen = t < T.split ? 0 : t < T.split + 300 ? 1 : t < T.split + 600 ? 2 : 3;
    const gp = gen === 0 ? 0 : clamp((t - T.split - (gen - 1) * 300) / 300);
    const counts = [1, 2, 4, 6], n = counts[gen], prev = counts[Math.max(0, gen - 1)];
    const spin = t / 1600, breathe = 1 + 0.06 * Math.sin(t / 140);
    const place = (k, m, rr) => { const a = spin + (k / m) * Math.PI * 2 - Math.PI / 2; return [cx + Math.cos(a) * rr, cy + Math.sin(a) * rr]; };
    g.globalCompositeOperation = bg === "#000" ? "lighter" : "source-over";
    for (let k = 0; k < n; k++) {
      const parent = Math.min(prev - 1, Math.floor((k * prev) / n));
      const [px, py] = gen === 0 ? [cx, cy] : place(parent, prev, prev === 1 ? 0 : ringR);
      const [qx, qy] = place(k, n, n === 1 ? 0 : ringR);
      const e = gen === 0 ? 1 : back(gp);
      let x = px + (qx - px) * e, y = py + (qy - py) * e;
      let r = (n === 1 ? S * 0.11 * breathe * ease(t / 500) : S * (0.11 / Math.sqrt(n) + 0.02)) * (gen === 3 ? 1 : 1);
      // the row: the six balls rise and shrink above the name
      if (gen === 3 && rise > 0) {
        const rx = cx + (k - 2.5) * fs * 0.42, rr = fs * 0.13;
        x += (rx - x) * rise; y += (rowY - y) * rise; r += (rr - r) * rise;
      }
      const col = gen === 3 ? C[k] : gen === 0 ? "#f2ecdc" : C[(k * 6 / n) | 0];
      g.fillStyle = col; g.globalAlpha = gen === 3 && rise > 0 ? 1 : 0.85;
      g.beginPath(); g.arc(x, y, Math.max(0.5, r), 0, Math.PI * 2); g.fill();
      if (gen > 0 && gp < 1) {                                   // the bridge to the sister cell, thinning
        g.globalAlpha = 0.5 * (1 - gp); g.strokeStyle = col; g.lineWidth = r * 1.2 * (1 - gp); g.lineCap = "round";
        g.beginPath(); g.moveTo(x, y); g.lineTo(px, py); g.stroke();
      }
    }
    g.globalAlpha = 1; g.globalCompositeOperation = "source-over";

    // the name, letter by letter, popping; a ball hopping from letter to letter, ending as the full stop
    let x = x0; const per = 85, tops = [];
    for (let i = 0; i < word.length; i++) {
      const ch = word[i], w = widths[i], a = clamp((t - T.letters - i * per) / 220);
      tops.push([x + w / 2, baseY - fs * 0.78]);
      if (ch !== " " && a > 0) {
        const s = back(a);
        g.save(); g.translate(x + w / 2, baseY); g.scale(s, s); g.globalAlpha = Math.min(1, a * 1.6);
        g.fillStyle = i > 5 ? C[(i - 6) % 6 === 0 ? 0 : 1] : "#f2ecdc";
        if (i > 5 && !byte) g.fillStyle = ["#ffd21a", "#ff8fd8", "#5cc8ff", "#17b26a"][(i - 6) % 4];
        g.textAlign = "center"; g.fillText(ch, 0, 0); g.restore();
      }
      x += w;
    }
    tops.push([x + fs * 0.18, baseY - fs * 0.08]);              // the full stop's place
    const hopT = (t - T.hop) / per;
    if (hopT > 0) {
      const i = Math.min(word.length, Math.floor(hopT)), f = Math.min(1, hopT - i);
      const [ax, ay] = tops[Math.max(0, i - 1)] || tops[0], [bx, by] = tops[Math.min(tops.length - 1, i)];
      const last = i >= word.length, hx = last ? bx : ax + (bx - ax) * f, hy = last ? by : ay + (by - ay) * f - Math.sin(f * Math.PI) * fs * 0.35;
      g.fillStyle = byte ? "#ff7a1a" : "#ff8fd8"; g.beginPath(); g.arc(hx, hy, fs * 0.11, 0, Math.PI * 2); g.fill();
    }

    // the line under the name (JIANT FM: BIO Synthetic System), spaced out, after the full stop lands
    if (sub) { const a = clamp((t - T.hop - word.length * per - 120) / 400); if (a > 0) {
      g.save(); g.globalAlpha = a; g.fillStyle = "#f2ecdc"; g.textAlign = "center"; g.font = `800 ${Math.max(11, fs * 0.2)}px ${font}`;
      if ("letterSpacing" in g) g.letterSpacing = `${Math.max(2, fs * 0.05)}px`; g.fillText(sub.toUpperCase(), cx, baseY + fs * 0.42); g.restore(); } }
    // what it holds: pills, one after another, under the name
    const pt = t - T.pills;
    if (pt > 0) {
      const ps = Math.max(11, Math.min(15, W / 34)); g.font = `800 ${ps}px ${font}`; g.textBaseline = "middle";
      const pad = ps * 0.9, gap = ps * 0.6, rows = []; let row = [], rw = 0, maxW = Math.min(W - 32, 760);
      for (const it of items) { const w = g.measureText(it.toUpperCase()).width + pad * 2 + ps * 1.1; if (rw + w > maxW && row.length) { rows.push([row, rw]); row = []; rw = 0; } row.push([it, w]); rw += w + gap; }
      if (row.length) rows.push([row, rw]);
      let y = baseY + fs * (sub ? 0.95 : 0.75), k = 0;
      for (const [r, w] of rows) {
        let px = cx - (w - gap) / 2;
        for (const [it, pw] of r) {
          const a = back(clamp((pt - k * 120) / 260)), h = ps * 2.1;
          if (a > 0) {
            g.save(); g.translate(px + pw / 2, y + h / 2); g.scale(a, a); g.globalAlpha = Math.min(1, a);
            g.strokeStyle = "rgba(242,236,220,.35)"; g.lineWidth = 1.5; g.beginPath(); g.roundRect(-pw / 2, -h / 2, pw, h, h / 2); g.stroke();
            g.fillStyle = C[k % 6]; g.beginPath(); g.arc(-pw / 2 + pad * 0.6 + ps * 0.3, 0, ps * 0.32, 0, Math.PI * 2); g.fill();
            g.fillStyle = "#f2ecdc"; g.textAlign = "left"; g.fillText(it.toUpperCase(), -pw / 2 + pad * 0.6 + ps * 0.95, 1);
            g.restore();
          }
          px += pw + gap; k++;
        }
        y += ps * 2.1 + gap;
      }
      g.textBaseline = "alphabetic";
    }
    if (t > T.end) { finish(); return; }
    requestAnimationFrame(frame);
  }
  const go = () => requestAnimationFrame(frame);
  if (document.fonts && document.fonts.load) Promise.race([document.fonts.load(`900 40px ${font}`), new Promise((r) => setTimeout(r, 600))]).then(go, go); else go();
  return finish;
}
