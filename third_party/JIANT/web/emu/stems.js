// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant)
// (JIANT 0.7.1) Stems from the browser: a backup file (the editor's or the installer's "Back up", felucca-backup) into
// a fresh copy of the firmware (felucca.wasm), then a song (its rows, as PLAY in SONG mode plays them) or the live
// section (a loop of n bars) rendered once per part with every other part left out of the mix (fx.c mix_skip: the
// part keeps running, only its sound and its sends are left out), and once whole. Each pass is a new device from
// the same flash and seed, so the stems line up to the sample and sum to the mix before the master (the master's
// leveler, limiter and clip are not linear: the MIX file is the master as the FM-1 plays it). Every stem carries its
// own share of the DELAY, REVERB and CHORUS buses: what the part sends, nothing of the others. 16-bit stereo WAVs at
// 44.1 kHz in one ZIP (stored, no compression). Runs as a module Worker (index.html) and imports into Node
// (stems_test.mjs, midi_test.mjs).
// (studio, the song's MIDI) The MIX pass also keeps the notes each track plays (notes-api.h: the firmware's MIDI OUT ALL,
// each track on its channel, every note-on with its note-off), placed in samples on the output: midi [{ t, track 1..6,
// data: [status, note, velocity] }] beside the WAVs, and as standard MIDI files in the ZIP: T1.mid .. T6.mid (type 0, the
// tracks that played notes) and SONG.mid (type 1: a tempo track, then one MTrk per track), PPQ 480, the tempo the song
// plays (GLO > BPM, each change where it happens), ticks from the samples at the render's rate. A note still
// held at the end of the render ends there. A note sounds 0..127 samples after the half it was sent in (the I2S half the
// ISR renders at once): it is placed on that half's middle, within 64 samples (1.5 ms) of where it sounds.
const RATE = 44100, BLOCK = 128, TRACKS = 6, HALF = 128;
// (V10.6p) 6 songs: 40..63; an older backup's songs 7, 8 (64..71) are left out
const SONG_IDS = [10, ...Array.from({ length: 24 }, (_, i) => 40 + i), 6, 7, 9, 0];   // the index, the songs, presets, live last

// ---------------------------------------------------------------------------------------------- CRC-32, WAV, ZIP
const CRC_T = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; }
  return t;
})();
export function crc32(bytes, crc = 0) {
  crc = ~crc >>> 0;
  for (let i = 0; i < bytes.length; i++) crc = CRC_T[(crc ^ bytes[i]) & 255] ^ (crc >>> 8);
  return (~crc) >>> 0;
}
const u16 = (v, a, o) => { a[o] = v & 255; a[o + 1] = (v >>> 8) & 255; };
const u32 = (v, a, o) => { u16(v & 0xFFFF, a, o); u16(v >>> 16, a, o + 2); };
/* a 16-bit stereo WAV of two Float32Arrays (clipped at full scale) */
export function wavStereo(l, r, rate = RATE) {
  const n = Math.min(l.length, r.length), out = new Uint8Array(44 + n * 4), dv = new DataView(out.buffer);
  const tag = (s, o) => { for (let i = 0; i < 4; i++) out[o + i] = s.charCodeAt(i); };
  tag("RIFF", 0); u32(36 + n * 4, out, 4); tag("WAVE", 8); tag("fmt ", 12); u32(16, out, 16); u16(1, out, 20); u16(2, out, 22);
  u32(rate, out, 24); u32(rate * 4, out, 28); u16(4, out, 32); u16(16, out, 34); tag("data", 36); u32(n * 4, out, 40);
  for (let i = 0, o = 44; i < n; i++, o += 4) {
    dv.setInt16(o, Math.max(-32768, Math.min(32767, Math.round(l[i] * 32767))), true);
    dv.setInt16(o + 2, Math.max(-32768, Math.min(32767, Math.round(r[i] * 32767))), true);
  }
  return out;
}
/* a ZIP archive of {name, data} entries, stored (method 0): local headers, the central directory, the end record */
export function zipStore(files, when = new Date()) {
  const dosTime = (when.getHours() << 11) | (when.getMinutes() << 5) | (when.getSeconds() >> 1);
  const dosDate = ((when.getFullYear() - 1980) << 9) | ((when.getMonth() + 1) << 5) | when.getDate();
  const enc = new TextEncoder(), parts = [], central = [];
  let off = 0;
  for (const f of files) {
    const name = enc.encode(f.name), crc = crc32(f.data), lh = new Uint8Array(30 + name.length), ch = new Uint8Array(46 + name.length);
    u32(0x04034B50, lh, 0); u16(20, lh, 4); u16(0, lh, 6); u16(0, lh, 8); u16(dosTime, lh, 10); u16(dosDate, lh, 12);
    u32(crc, lh, 14); u32(f.data.length, lh, 18); u32(f.data.length, lh, 22); u16(name.length, lh, 26); u16(0, lh, 28); lh.set(name, 30);
    u32(0x02014B50, ch, 0); u16(20, ch, 4); u16(20, ch, 6); u16(0, ch, 8); u16(0, ch, 10); u16(dosTime, ch, 12); u16(dosDate, ch, 14);
    u32(crc, ch, 16); u32(f.data.length, ch, 20); u32(f.data.length, ch, 24); u16(name.length, ch, 28); u16(0, ch, 30); u16(0, ch, 32);
    u16(0, ch, 34); u16(0, ch, 36); u32(0, ch, 38); u32(off, ch, 42); ch.set(name, 46);
    parts.push(lh, f.data); central.push(ch);
    off += lh.length + f.data.length;
  }
  const cdSize = central.reduce((n, c) => n + c.length, 0), end = new Uint8Array(22);
  u32(0x06054B50, end, 0); u16(0, end, 4); u16(0, end, 6); u16(files.length, end, 8); u16(files.length, end, 10); u32(cdSize, end, 12); u32(off, end, 16); u16(0, end, 20);
  const total = off + cdSize + 22, out = new Uint8Array(total);
  let p = 0;
  for (const a of [...parts, ...central, end]) { out.set(a, p); p += a.length; }
  return out;
}
/* the entries of a stored ZIP (zipStore's, method 0): [{ name, data }] */
export function unzipStore(zip) {
  const z = zip instanceof Uint8Array ? zip : new Uint8Array(zip), dv = new DataView(z.buffer, z.byteOffset, z.byteLength), dec = new TextDecoder(), out = [];
  for (let o = 0; o + 30 <= z.length && dv.getUint32(o, true) === 0x04034B50;) {
    const size = dv.getUint32(o + 18, true), nl = dv.getUint16(o + 26, true), xl = dv.getUint16(o + 28, true), at = o + 30 + nl + xl;
    out.push({ name: dec.decode(z.subarray(o + 30, o + 30 + nl)), data: z.subarray(at, at + size) });
    o = at + size;
  }
  return out;
}

// ---------------------------------------------------------------------------------------------- MIDI
export const PPQ = 480;
const NOTE_ON = 0x90, NOTE_OFF = 0x80;
/* the captured notes, well formed: in time order, a note-on struck again while it sounds ends first, a note-off with no
 * note-on dropped, every note-on before `end` (the render's length) with its note-off at or before it; note-ons from
 * `end` on are left out */
export function pairNotes(raw, end) {
  const open = new Set(), out = [];
  for (const e of [...raw].sort((a, b) => a.t - b.t)) {
    const st = e.data[0], on = (st & 0xF0) === NOTE_ON && e.data[2] > 0, off = (st & 0xF0) === NOTE_OFF || ((st & 0xF0) === NOTE_ON && !e.data[2]);
    const key = e.track * 128 + e.data[1], ch = (e.track - 1) & 15;
    if (on) {
      if (e.t >= end) continue;
      if (open.has(key)) out.push({ t: e.t, track: e.track, data: [NOTE_OFF | ch, e.data[1], 0] });
      open.add(key);
      out.push({ t: e.t, track: e.track, data: [st, e.data[1], e.data[2]] });
    } else if (off && open.delete(key)) out.push({ t: Math.min(e.t, end), track: e.track, data: [NOTE_OFF | ch, e.data[1], 0] });
  }
  for (const key of open) out.push({ t: end, track: key >> 7, data: [NOTE_OFF | ((key >> 7) - 1), key & 127, 0] });
  return out;
}
/* samples -> ticks over a tempo map [{ t, beat }] (beat: samples a quarter note, from t on) */
export function ticker(tempo, ppq = PPQ) {
  const map = tempo.length ? tempo : [{ t: 0, beat: RATE / 2 }];
  return (t) => {
    let ticks = 0;
    for (let i = 0; i < map.length && map[i].t < t; i++) ticks += (Math.min(t, i + 1 < map.length ? map[i + 1].t : Infinity) - map[i].t) * ppq / map[i].beat;
    return Math.round(ticks);
  };
}
const vlq = (n) => { const b = [n & 127]; while ((n >>>= 7)) b.unshift((n & 127) | 128); return b; };
const ascii = (s) => [...s].map((c) => c.charCodeAt(0) & 127);
/* one MTrk of [{ tick, bytes }] (stable by tick), its end-of-track after the last */
function mtrk(evs) {
  const body = [];
  let last = 0;
  for (const e of evs.map((e, i) => ({ ...e, i })).sort((a, b) => a.tick - b.tick || a.i - b.i)) { body.push(...vlq(e.tick - last), ...e.bytes); last = e.tick; }
  body.push(0, 0xFF, 0x2F, 0);
  return [0x4D, 0x54, 0x72, 0x6B, (body.length >>> 24) & 255, (body.length >>> 16) & 255, (body.length >>> 8) & 255, body.length & 255, ...body];
}
const mthd = (format, ntrk, ppq) => [0x4D, 0x54, 0x68, 0x64, 0, 0, 0, 6, 0, format, 0, ntrk, (ppq >> 8) & 255, ppq & 255];
/* the tempo track's events: name, 4/4, each tempo (microseconds a quarter note) at its tick */
function tempoEvents(tempo, tick, name, rate) {
  const evs = [{ tick: 0, bytes: [0xFF, 0x03, ...vlq(name.length), ...ascii(name)] }, { tick: 0, bytes: [0xFF, 0x58, 4, 4, 2, 24, 8] }];
  for (const m of tempo.length ? tempo : [{ t: 0, beat: rate / 2 }]) {
    const us = Math.max(1, Math.min(0xFFFFFF, Math.round(m.beat * 1e6 / rate)));
    evs.push({ tick: tick(m.t), bytes: [0xFF, 0x51, 3, (us >> 16) & 255, (us >> 8) & 255, us & 255] });
  }
  return evs;
}
/* standard MIDI files of paired notes: T<k>.mid (type 0) for each track with notes, SONG.mid (type 1: the tempo track,
 * then T1..T<tracks>, one MTrk each) */
export function midiFiles(notes, tempo, tracks = TRACKS, rate = RATE, ppq = PPQ) {
  const tick = ticker(tempo, ppq), files = [], song = [tempoEvents(tempo, tick, "JIANT FM", rate)];
  for (let k = 1; k <= tracks; k++) {
    const evs = notes.filter((e) => e.track === k).map((e) => ({ tick: tick(e.t), bytes: e.data.slice(0, 3) }));
    const name = { tick: 0, bytes: [0xFF, 0x03, 2, ...ascii("T" + k)] };
    song.push([name, ...evs]);
    if (evs.length) files.push({ name: `T${k}.mid`, data: new Uint8Array([...mthd(0, 1, ppq), ...mtrk([...tempoEvents(tempo, tick, "T" + k, rate), ...evs])]) });
  }
  files.push({ name: "SONG.mid", data: new Uint8Array([...mthd(1, song.length, ppq), ...song.flatMap(mtrk)]) });
  return files;
}

// ---------------------------------------------------------------------------------------------- the device
/* a fresh device from the wasm bytes with the backup's objects in it (web_bk_put, felucca_web.c): the song index and
 * the songs' sections into its flash, the user presets, the live music last */
export async function deviceFromBackup(wasmBytes, backup, seed = 0x4A49414E) {
  const { instance } = await WebAssembly.instantiate(wasmBytes, {});
  const ex = instance.exports, mem = ex.memory;
  ex._initialize();
  ex.web_nor_erase();
  ex.web_master(1023);                                  // the MASTER knob full: the DAC path at the mix's level
  if (ex.web_seed) ex.web_seed(seed);
  ex.web_boot();
  const buf = ex.web_bk_buf(), max = ex.web_bk_max(), byId = new Map((backup?.objects || []).map((o) => [o.id, o]));
  for (const id of SONG_IDS) {
    const o = byId.get(id);
    if (!o || !o.bytes || !o.bytes.length) continue;
    if (o.bytes.length > max) throw new Error(`backup object ${id}: ${o.bytes.length} bytes, more than the device takes`);
    new Uint8Array(mem.buffer, buf, o.bytes.length).set(o.bytes);
    const rc = ex.web_bk_put(id, o.bytes.length);
    if (rc) throw new Error(`backup object ${id} refused (${rc === 2 ? "not a valid object" : rc === 4 ? "flash write failed" : "unknown id"})`);
  }
  return { ex, mem };
}
/* one pass: the song (opts.mode "song", opts.song 0..5) or the live section looped opts.bars bars, with the parts of
 * skipMask left out; opts.tail seconds after the end (the FX tails); frames capped at opts.maxFrames. Returns {l, r};
 * with opts.capture (and a firmware with notes-api.h) also midi (the notes as sent, not yet paired: pairNotes) and
 * tempo [{ t, bpm, beat }] (beat: the samples a quarter note lasts at bpm, from sample t on) */
export function renderPass(dev, skipMask, opts, onFrames) {
  const { ex, mem } = dev, tail = Math.round((opts.tail ?? 3) * RATE), maxFrames = opts.maxFrames ?? RATE * 60 * 20;
  const l = [], r = [], capture = !!(opts.capture && ex.web_notes && ex.web_midi_take && ex.web_ring_lag), midi = [], tempo = [];
  let frames = 0, started = false, ending = -1, loopEnd = -1;
  ex.web_mix_skip(skipMask & 63);
  if (capture) { ex.web_notes(1); while (ex.web_midi_take() !== 0); }
  if (opts.mode === "song") {
    if (ex.web_song_select((opts.song | 0) & 7) && ex.web_song_cur() !== ((opts.song | 0) & 7)) throw new Error("the song could not be selected (stop the device first)");
    if (!ex.web_song_rows()) throw new Error(`song ${((opts.song | 0) & 7) + 1} has no rows: nothing to render`);
    const rc = ex.web_song_play();
    if (rc) throw new Error(rc === 1 ? "the song has no rows" : rc === 2 ? "the device is busy" : `section ${"ABCD"[rc - 3] || "?"} is empty`);
    const end = ex.web_song_end(), times = end === 255 ? (opts.loops || 1) : end >= 2 ? end : 1;   // a LOOP song: once round (opts.loops)
    loopEnd = times * ex.web_song_bars() * 4 * ex.web_beat_samples();   // (the rows' bars; the chain stops on its own before it unless it loops)
  } else {
    loopEnd = Math.max(1, opts.bars | 0) * 4 * ex.web_beat_samples();
    ex.web_play(1);
  }
  while (frames < maxFrames) {
    const lag = capture ? ex.web_ring_lag() : 0;
    ex.web_render(BLOCK);
    if (capture) {
      for (let p; (p = ex.web_midi_take()) !== 0;) {                 // (USB-MIDI packets: CIN, status, data 1, data 2)
        const st = (p >>> 8) & 255, type = st & 0xF0;
        if ((type === NOTE_ON || type === NOTE_OFF) && (st & 15) < TRACKS)
          midi.push({ t: frames + lag + HALF / 2, track: (st & 15) + 1, data: [st, (p >>> 16) & 127, (p >>> 24) & 127] });
      }
      const bpm = ex.web_bpm ? ex.web_bpm() : 60 * RATE / ex.web_beat_samples();   // (FS * 60 samples are BPM beats)
      if (bpm > 0 && (!tempo.length || tempo[tempo.length - 1].bpm !== bpm)) tempo.push({ t: tempo.length ? frames + lag : 0, bpm, beat: 60 * RATE / bpm });
    }
    l.push(new Float32Array(mem.buffer, ex.web_out_l(), BLOCK).slice());
    r.push(new Float32Array(mem.buffer, ex.web_out_r(), BLOCK).slice());
    frames += BLOCK;
    if (onFrames && !(frames % (BLOCK * 64))) onFrames(frames);
    if (ending >= 0) { if (frames >= ending) break; continue; }
    const playing = ex.web_playing();
    if (playing) started = true;
    if (opts.mode === "song") {
      if (started && !playing) ending = frames + tail;            // the song's end (the chain stopped the transport)
      else if (!started && frames > RATE) throw new Error("the song did not start");
      else if (frames >= loopEnd) { ex.web_play(0); ending = frames + tail; }   // a LOOP song: its rows once round
    } else if (frames >= loopEnd) { ex.web_play(0); ending = frames + tail; }
  }
  const n = ending >= 0 ? Math.min(ending, frames) : frames, L = new Float32Array(n), R = new Float32Array(n);
  for (let i = 0, o = 0; i < l.length && o < n; i++, o += BLOCK) { L.set(l[i].subarray(0, Math.min(BLOCK, n - o)), o); R.set(r[i].subarray(0, Math.min(BLOCK, n - o)), o); }
  if (capture) ex.web_notes(0);
  return capture ? { l: L, r: R, midi, tempo } : { l: L, r: R };
}
/* every stem: T1..T6 (the parts the device plays: TRACKS 4 leaves 5 and 6 out) each alone, then MIX (all), as WAV
 * files, trimmed to one length. Silent parts are left out of the files. opts.stems: the parts to render alone ([]: the
 * MIX only); opts.midi false: no MIDI. onProgress(step, steps, text). Returns { files, seconds, passes, zip, midi (paired,
 * pairNotes; null when this firmware cannot tell its notes), tempo, rate } */
export async function renderStems(wasmBytes, backup, opts = {}, onProgress = () => {}) {
  const files = [], passes = [];
  const first = await deviceFromBackup(wasmBytes, backup);
  const live = first.ex.web_trk_live ? first.ex.web_trk_live() : TRACKS;
  const stems = (opts.stems || Array.from({ length: live }, (_, i) => i)).filter((k) => k < live);
  const steps = stems.length + 1;
  onProgress(0, steps, "MIX");
  const mix = renderPass(first, 0, { ...opts, capture: opts.midi !== false }, (f) => onProgress(0, steps, `MIX ${(f / RATE).toFixed(0)} s`));
  const n = mix.l.length, midi = mix.midi ? pairNotes(mix.midi, n) : null;
  for (let s = 0; s < stems.length; s++) {
    const k = stems[s];
    onProgress(s + 1, steps, `T${k + 1}`);
    const dev = await deviceFromBackup(wasmBytes, backup);
    const skip = (63 & ~(1 << k)) & 63;
    const p = renderPass(dev, skip, { ...opts, maxFrames: n }, (f) => onProgress(s + 1, steps, `T${k + 1} ${(f / RATE).toFixed(0)} s`));
    let peak = 0;
    for (let i = 0; i < p.l.length; i++) peak = Math.max(peak, Math.abs(p.l[i]), Math.abs(p.r[i]));
    passes.push({ k, peak, n: p.l.length });
    if (peak > 1 / 32768) files.push({ name: `T${k + 1}.wav`, data: wavStereo(p.l.subarray(0, n), p.r.subarray(0, n)) });
  }
  files.push({ name: "MIX.wav", data: wavStereo(mix.l, mix.r) });
  if (midi) files.push(...midiFiles(midi, mix.tempo, live));
  return { files, seconds: n / RATE, passes, zip: zipStore(files), midi, tempo: mix.tempo || [], rate: RATE };
}

// ---------------------------------------------------------------------------------------------- the Worker
if (typeof self !== "undefined" && typeof WorkerGlobalScope !== "undefined" && self instanceof WorkerGlobalScope) {
  self.onmessage = async (e) => {
    const { wasm, backup, opts } = e.data;
    try {
      const out = await renderStems(wasm, backup, opts, (step, steps, text) => self.postMessage({ type: "progress", step, steps, text }));
      self.postMessage({ type: "done", zip: out.zip, seconds: out.seconds, files: out.files.map((f) => f.name), passes: out.passes,
                         midi: out.midi || [], midiOk: !!out.midi, tempo: out.tempo, rate: out.rate }, [out.zip.buffer]);
    } catch (err) {
      self.postMessage({ type: "error", message: String((err && err.message) || err) });
    }
  };
}
