/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant)
 * (JIANT EAR) a sound file into an EAR slot (firmware/src/smp.c), in the browser: mono, resampled to the slot's rate,
 * trimmed and normalised, then mu-law 8-bit (a byte a frame) or IMA-ADPCM (blocks of 32 frames in 20 bytes: the first
 * frame exact, the step index, 31 nibbles), decoded exactly as the firmware decodes it. And the SAMPLES requests
 * (cmd 110, firmware/src/editor_smp.c). The editor (web/editor.html) and the tests (web/ear/smp_test.mjs) use it */
(function (root) {
  "use strict";
  const FS = 44100, BLK = 32, BB = 20, MAXFR = 65504, CMD = 110;
  const STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88,
    97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
    5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086,
    29794, 32767];
  const IDX = [-1, -1, -1, -1, 2, 4, 6, 8];
  const FMT = { ADPCM: 0, ULAW: 1 };
  /* one ADPCM step, the firmware's adp_dec: [pred, idx] after nibble n */
  function adpDec(pred, idx, n) {
    const st = STEP[idx];
    let d = st >> 3;
    if (n & 1) d += st >> 2;
    if (n & 2) d += st >> 1;
    if (n & 4) d += st;
    let p = n & 8 ? pred - d : pred + d;
    p = p < -32768 ? -32768 : p > 32767 ? 32767 : p;
    let i = idx + IDX[n & 7];
    i = i < 0 ? 0 : i > 88 ? 88 : i;
    return [p, i];
  }
  /* a block of 32 frames (Int16) from index idx: its bytes and its squared error; each nibble the one that lands
   * nearest (the decoder's own arithmetic: no drift) */
  function adpBlock(x, o, idx0, out, oo) {
    let pred = x[o], idx = idx0, err = 0;
    if (out) { out[oo] = pred & 255; out[oo + 1] = (pred >> 8) & 255; out[oo + 2] = idx0; out[oo + 3] = 0; }
    for (let k = 0; k < BLK - 1; k++) {
      const want = x[o + k + 1];
      let bn = 0, be = Infinity, bp = 0, bi = 0;
      for (let n = 0; n < 16; n++) {
        const [p, i] = adpDec(pred, idx, n), e = (p - want) * (p - want);
        if (e < be) { be = e; bn = n; bp = p; bi = i; }
      }
      err += be; pred = bp; idx = bi;
      if (out) { const b = oo + 4 + (k >> 1); out[b] = k & 1 ? (out[b] & 15) | (bn << 4) : bn; }
    }
    return { err, idx };
  }
  function adpcmEncode(x) {
    const nb = x.length / BLK, out = new Uint8Array(nb * BB);
    let idx = 24;
    for (let b = 0; b < nb; b++) {
      /* the block's start index: the last block's end, or the best of a few round it */
      let best = idx, be = Infinity;
      for (const c of [idx, idx - 8, idx - 4, idx + 4, idx + 8, 0, 12, 24, 36, 48]) {
        if (c < 0 || c > 88) continue;
        const r = adpBlock(x, b * BLK, c, null, 0);
        if (r.err < be) { be = r.err; best = c; }
      }
      idx = adpBlock(x, b * BLK, best, out, b * BB).idx;
    }
    return out;
  }
  function ulawEnc(v) {
    let sign = 0, e = 0;
    if (v < 0) { sign = 0x80; v = -v; }
    const m = Math.min(v, 32635) + 0x84;
    while (e < 7 && m >> (e + 8)) e++;
    return ~(sign | (e << 4) | ((m >> (e + 3)) & 15)) & 255;
  }
  function ulawDec(u) {
    u = ~u & 255;
    const t = (((u & 15) << 3) + 0x84) << ((u >> 4) & 7);
    return u & 0x80 ? 0x84 - t : t - 0x84;
  }
  /* the slot's frames decoded (for the editor's picture and the tests) */
  function decode(bytes, fmt, fr) {
    const y = new Int16Array(fr);
    if (fmt === FMT.ULAW) { for (let i = 0; i < fr; i++) y[i] = ulawDec(bytes[i]); return y; }
    for (let b = 0; b < fr / BLK; b++) {
      const o = b * BB;
      let p = (bytes[o] | (bytes[o + 1] << 8)) << 16 >> 16, idx = bytes[o + 2];
      y[b * BLK] = p;
      for (let k = 0; k < BLK - 1; k++) {
        [p, idx] = adpDec(p, idx, (bytes[o + 4 + (k >> 1)] >> ((k & 1) << 2)) & 15);
        y[b * BLK + k + 1] = p;
      }
    }
    return y;
  }
  const bytesOf = (fr, fmt) => (fmt === FMT.ULAW ? fr : (fr / BLK) * BB);
  /* the most frames that fit room bytes */
  const framesFor = (room, fmt) => Math.min(MAXFR, fmt === FMT.ULAW ? room : Math.floor(room / BB) * BLK) & ~(BLK - 1);

  /* a WAV file (PCM 8/16/24/32-bit or float 32) -> {rate, ch: [Float32Array..]}; for the tests (the browser decodes
   * anything with decodeAudioData) */
  function parseWav(buf) {
    const dv = new DataView(buf.buffer || buf, buf.byteOffset || 0, buf.byteLength);
    const tag = (o) => String.fromCharCode(dv.getUint8(o), dv.getUint8(o + 1), dv.getUint8(o + 2), dv.getUint8(o + 3));
    if (tag(0) !== "RIFF" || tag(8) !== "WAVE") throw new Error("not a WAV");
    let o = 12, fmt = null, data = null;
    while (o + 8 <= dv.byteLength) {
      const id = tag(o), n = dv.getUint32(o + 4, true);
      if (id === "fmt ") fmt = { code: dv.getUint16(o + 8, true), ch: dv.getUint16(o + 10, true), rate: dv.getUint32(o + 12, true), bits: dv.getUint16(o + 22, true) };
      if (id === "data") data = { o: o + 8, n: Math.min(n, dv.byteLength - o - 8) };
      o += 8 + n + (n & 1);
    }
    if (!fmt || !data) throw new Error("no fmt or data");
    const bps = fmt.bits / 8, nf = Math.floor(data.n / (bps * fmt.ch)), ch = [];
    for (let c = 0; c < fmt.ch; c++) ch.push(new Float32Array(nf));
    for (let i = 0; i < nf; i++)
      for (let c = 0; c < fmt.ch; c++) {
        const p = data.o + (i * fmt.ch + c) * bps;
        let v;
        if (fmt.code === 3 && bps === 4) v = dv.getFloat32(p, true);
        else if (bps === 1) v = (dv.getUint8(p) - 128) / 128;
        else if (bps === 2) v = dv.getInt16(p, true) / 32768;
        else if (bps === 3) v = ((dv.getUint8(p) | (dv.getUint8(p + 1) << 8) | (dv.getInt8(p + 2) << 16))) / 8388608;
        else v = dv.getInt32(p, true) / 2147483648;
        ch[c][i] = v;
      }
    return { rate: fmt.rate, ch };
  }
  /* mono, at rate out (a windowed-sinc low-pass when going down, linear otherwise) */
  function toMono(ch) {
    const n = ch[0].length, y = new Float32Array(n);
    for (const c of ch) for (let i = 0; i < n; i++) y[i] += c[i] / ch.length;
    return y;
  }
  function resample(x, rin, rout) {
    if (rin === rout) return x;
    const ratio = rin / rout, n = Math.floor(x.length / ratio), y = new Float32Array(n);
    const cut = Math.min(1, rout / rin) * 0.94, W = ratio > 1 ? Math.ceil(8 * ratio) : 0;
    for (let i = 0; i < n; i++) {
      const t = i * ratio;
      if (!W) { const a = Math.floor(t), f = t - a; y[i] = (x[a] || 0) * (1 - f) + (x[a + 1] || 0) * f; continue; }
      let s = 0, ws = 0;
      for (let k = Math.ceil(t - W); k <= t + W; k++) {
        if (k < 0 || k >= x.length) continue;
        const d = k - t, sinc = d === 0 ? 1 : Math.sin(Math.PI * cut * d) / (Math.PI * cut * d);
        const w = 0.5 + 0.5 * Math.cos((Math.PI * d) / (W + 1)), g = sinc * w;
        s += x[k] * g; ws += g;
      }
      y[i] = ws ? s / ws : 0;
    }
    return y;
  }
  /* the slot from mono samples at rate: {bytes, fr, fmt, sh, peak, cut}. opt: sh (0 44.1 kHz, 1 22.05, 2 11.025),
   * fmt, trim (the silence at the start, under -50 dB), norm (the peak to -1 dB), room (the bytes the arena takes) */
  function prepare(mono, rate, opt = {}) {
    const sh = opt.sh ?? 1, fmt = opt.fmt ?? FMT.ULAW;
    let x = resample(mono, rate, FS >> sh);
    if (opt.trim !== false) {
      let a = 0;
      while (a < x.length && Math.abs(x[a]) < 0.00316) a++;
      x = x.subarray(Math.max(0, a - 16));
    }
    let peak = 0;
    for (let i = 0; i < x.length; i++) peak = Math.max(peak, Math.abs(x[i]));
    const g = opt.norm !== false && peak > 0.0001 ? 0.891 / peak : 1;
    const max = framesFor(opt.room ?? Infinity, fmt);
    let fr = Math.min(Math.ceil(x.length / BLK) * BLK, max);
    const cut = x.length > fr;
    fr = Math.max(fr, BLK);
    const s = new Int16Array(fr), fade = Math.min(256, fr >> 3);
    for (let i = 0; i < fr; i++) {
      let v = (x[i] || 0) * g;
      if (cut && i >= fr - fade) v *= (fr - i) / fade;     /* (cut short: a fade, no click) */
      s[i] = Math.max(-32768, Math.min(32767, Math.round(v * 32767)));
    }
    let bytes;
    if (fmt === FMT.ULAW) { bytes = new Uint8Array(fr); for (let i = 0; i < fr; i++) bytes[i] = ulawEnc(s[i]); }
    else bytes = adpcmEncode(s);
    return { bytes, fr, fmt, sh, peak: peak * g, cut, secs: fr / (FS >> sh), pcm: s };
  }
  /* SysEx helpers: u21, 7-bit packing (groups: msb byte, then up to 7 bytes) */
  const u21 = (v) => [v & 127, (v >> 7) & 127, (v >> 14) & 127];
  const r21 = (a, o) => a[o] | (a[o + 1] << 7) | (a[o + 2] << 14);
  function pack7(b) {
    const out = [];
    for (let i = 0; i < b.length; i += 7) {
      const k = Math.min(7, b.length - i);
      let m = 0;
      for (let j = 0; j < k; j++) m |= (b[i + j] >> 7) << j;
      out.push(m);
      for (let j = 0; j < k; j++) out.push(b[i + j] & 127);
    }
    return out;
  }
  const name5 = (s) => { const a = []; for (const c of String(s).toUpperCase().replace(/[^ -~]/g, "").slice(0, 5)) a.push(c.charCodeAt(0)); while (a.length < 5) a.push(0); return a; };
  const req = {
    list: () => [CMD, [0]],
    begin: (slot, fmt, sh, root, fr, name) => [CMD, [1, slot, fmt, sh, root, ...u21(fr), ...name5(name)]],
    data: (off, bytes) => [CMD, [2, ...u21(off), ...pack7(bytes)]],
    end: () => [CMD, [3]],
    save: () => [CMD, [4]],
    reset: (slot) => [CMD, [5, slot]],
    read: (slot, off, n) => [CMD, [6, slot, ...u21(off), ...u21(n)]],
    chop: (slot) => [CMD, [7, slot]],
  };
  function unpack7(a) {
    const out = [];
    for (let i = 0; i < a.length;) {
      const m = a[i++], k = Math.min(7, a.length - i);
      for (let j = 0; j < k; j++) out.push(a[i++] | (((m >> j) & 1) << 7));
    }
    return Uint8Array.from(out);
  }
  function parseList(a) {
    if (a[0] !== 0 || a[1] !== 0) return null;
    const n = a[2], o = { n, arenaFree: r21(a, 3), bankFree: r21(a, 6), slots: [] };
    let p = 9;
    for (let k = 0; k < n; k++, p += 13)
      o.slots.push({ user: a[p], saved: a[p + 1], fmt: a[p + 2], sh: a[p + 3], root: a[p + 4], fr: r21(a, p + 5),
                     name: String.fromCharCode(...a.slice(p + 8, p + 13).filter((c) => c)) });
    return o;
  }
  const RC = ["OK", "bad request", "no room: save or reset first", "busy", "flash failed", "out of order", "no hits found"];
  /* the whole slot through send(req) -> reply's bytes after cmd (the editor's link.request); onProgress(0..1) */
  async function upload(send, slot, p, name, root = 60, onProgress) {
    const CH = 448;                                       /* (pack7: 512 bytes a frame, under the device's 640) */
    const chk = (a, what) => { if (a[1] !== 0) throw new Error(what + ": " + (RC[a[1]] || "rc " + a[1])); };
    chk(await send(req.begin(slot, p.fmt, p.sh, root, p.fr, name)), "BEGIN");
    for (let o = 0; o < p.bytes.length; o += CH) {
      chk(await send(req.data(o, p.bytes.subarray(o, o + CH))), "DATA");
      if (onProgress) onProgress(Math.min(1, (o + CH) / p.bytes.length));
    }
    chk(await send(req.end()), "END");
  }
  /* the slot's bytes back from the device (READ, op 6): {bytes, pcm (Int16, as it plays), rate} */
  async function download(send, slot, s, onProgress) {
    const CH = 448, len = bytesOf(s.fr, s.fmt), bytes = new Uint8Array(len);
    for (let o = 0; o < len; o += CH) {
      const a = await send(req.read(slot, o, Math.min(CH, len - o)));
      if (a[0] !== 6 || a[1] !== 0) throw new Error("READ: " + (RC[a[1]] || "rc " + a[1]));
      bytes.set(unpack7(a.slice(2)).subarray(0, len - o), o);
      if (onProgress) onProgress(Math.min(1, (o + CH) / len));
    }
    return { bytes, pcm: decode(bytes, s.fmt, s.fr), rate: FS >> s.sh };
  }
  /* a 16-bit mono WAV of pcm (Int16) at rate */
  function wavOf(pcm, rate) {
    const b = new ArrayBuffer(44 + pcm.length * 2), v = new DataView(b), w = (o, t) => { for (let i = 0; i < 4; i++) v.setUint8(o + i, t.charCodeAt(i)); };
    w(0, "RIFF"); v.setUint32(4, 36 + pcm.length * 2, true); w(8, "WAVE"); w(12, "fmt "); v.setUint32(16, 16, true);
    v.setUint16(20, 1, true); v.setUint16(22, 1, true); v.setUint32(24, rate, true); v.setUint32(28, rate * 2, true);
    v.setUint16(32, 2, true); v.setUint16(34, 16, true); w(36, "data"); v.setUint32(40, pcm.length * 2, true);
    for (let i = 0; i < pcm.length; i++) v.setInt16(44 + i * 2, pcm[i], true);
    return new Uint8Array(b);
  }
  const api = { FS, BLK, BB, MAXFR, CMD, FMT, RC, prepare, decode, parseWav, toMono, resample, bytesOf, framesFor,
                adpcmEncode, ulawEnc, ulawDec, pack7, unpack7, u21, r21, req, parseList, upload, download, wavOf };
  if (typeof module === "object" && module.exports) module.exports = api;
  else root.EarSmp = api;
})(typeof window !== "undefined" ? window : globalThis);
