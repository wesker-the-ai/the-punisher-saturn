/* The disc's sound from the sound board's output, with whole numbers only: the same bytes as exec_clip of
 * tools/sound_regen.py and the last part of tools/sound_tracks.py (numpy int64 there, doubles holding exact
 * integers here; every division is a floor).
 *
 *   soundRender(board files, code, packet, seconds, boot) -> Int16Array (stereo, 312500/13 Hz)
 *   soundClip(pcm, op, rows)       -> Int8Array   one effect clip; op: an entry of recipe.json "clips",
 *                                                rows: the PH x TAPS coefficients of op.word (soundFilters)
 *   soundFilters(bytes, recipe)    -> { word: Int16Array }   filters.bin
 *   soundTrack(pcm44, t, gain)     -> Uint8Array  one CD track (whole sectors); t: an entry of tracks.json
 */
'use strict';
const SM_PH = 64, SM_TAPS = 48, SM_QB = 14;
function smDiv(a, b) {            // floor(a / b) for whole numbers below 2^53, b > 0
  let q = Math.floor(a / b); const r = a - q * b;
  if (r < 0) q--; else if (r >= b) q++;
  return q;
}
function soundRender(files, code, packet, seconds, boot) {
  const board = soundBoard(files.program, files.samples, files.dsp);
  board.run(boot); board.send(0xff00, null); board.run(0.67072);
  board.send(code, packet); board.record(true); board.run(seconds);
  return board.take();
}
function soundFilters(bytes, recipe) {
  const out = {}, n = SM_PH * SM_TAPS;
  recipe.filters.forEach((word, k) => {
    const rows = new Int16Array(n);
    for (let i = 0; i < n; i++) { const o = (k * n + i) * 2; rows[i] = ((bytes[o] << 8) | bytes[o + 1]) << 16 >> 16; }
    out[parseInt(word, 16)] = rows;
  });
  return out;
}
function smMono(pcm, from, count, mode) {      // frames from..from+count; past the end: silence
  const m = new Float64Array(count), frames = pcm.length >> 1;
  for (let i = 0; i < count; i++) {
    const f = from + i;
    if (f >= 0 && f < frames) m[i] = mode === 0 ? pcm[2 * f] + pcm[2 * f + 1] : pcm[2 * f + (mode === 2 ? 1 : 0)];
  }
  return m;
}
function smResample(m, rows, count, num, den, circular) {
  const out = new Float64Array(count), n = m.length, half = SM_TAPS / 2 - 1;
  for (let k = 0; k < count; k++) {
    const pos = k * num, i0 = smDiv(pos, den), ph = smDiv((pos - i0 * den) * SM_PH, den), c = ph * SM_TAPS;
    let acc = 0;
    for (let j = 0; j < SM_TAPS; j++) {
      let i = i0 - half + j;
      if (circular) { i %= n; if (i < 0) i += n; } else if (i < 0 || i >= n) continue;
      acc += m[i] * rows[c + j];
    }
    out[k] = Math.floor(acc / 16384);
  }
  return out;
}
function soundClip(pcm, op, rows) {
  const n = op.length, b = op.begin, f = op.fade, m = smMono(pcm, b, n, op.mode);
  if (op.loop === 2) {
    const w = smMono(pcm, b - f, f, op.mode);
    for (let i = 0; i < f; i++) m[n - f + i] = smDiv(m[n - f + i] * (f - 1 - i) + w[i] * i, f - 1);
  } else if (!op.loop && f > 1) {
    for (let i = 0; i < f; i++) m[n - f + i] = smDiv(m[n - f + i] * (f - 1 - i), f - 1);
  }
  const r = op.loop ? smResample(m, rows, op.count, n, op.count, true) : smResample(m, rows, op.count, op.num, op.den, false);
  const out = new Int8Array(op.count + (op.count & 1));
  for (let k = 0; k < op.count; k++) { const y = Math.floor((r[k] * op.mul + 32768) / 65536); out[k] = y < -128 ? -128 : y > 127 ? 127 : y; }
  if (op.count & 1) out[op.count] = op.loop ? out[0] : 0;
  return out;
}
function soundTrack(pcm44, t, gain) {
  const frames = t.frames, fade = t.fade, bytes = frames * 4, out = new Uint8Array(bytes + (2352 - bytes % 2352) % 2352);
  if (pcm44.length < frames * 2) throw new Error('track ' + t.track + ': the board gave too few samples');
  const view = new DataView(out.buffer);
  for (let i = 0; i < frames; i++) {
    for (let ch = 0; ch < 2; ch++) {
      let y = pcm44[2 * i + ch] * gain;
      if (fade && i >= frames - fade) y = smDiv(y * (fade - 1 - (i - (frames - fade))), fade - 1);
      view.setInt16(4 * i + 2 * ch, y < -32768 ? -32768 : y > 32767 ? 32767 : y, true);
    }
  }
  return out;
}
if (typeof module !== 'undefined') module.exports = { soundRender, soundFilters, soundClip, soundTrack };
