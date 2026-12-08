/* Integer resampler for the sound board's samples: the same as tools/host/sound_resample.c, bit for bit.
 *   soundResample(tableBytes, Int16Array input, channels) -> Int16Array
 * The table (tools/sound_filter.py) gives the ratio and the filter. Output n sits at input position n*M/L; its
 * coefficients are the two nearest rows of the table, blended in 1/256. */
'use strict';
function soundResample(table, input, channels) {
  const u16 = (o) => table[o] | (table[o + 1] << 8), u32 = (o) => (u16(o) | (u16(o + 2) << 16)) >>> 0;
  const phases = u16(4), taps = u16(6), L = u32(8), M = u32(12);
  const rows = new Int16Array(table.buffer.slice(table.byteOffset + 16, table.byteOffset + 16 + (phases + 1) * taps * 2));
  const frames = Math.floor(input.length / channels), outFrames = Math.floor(frames * L / M), out = new Int16Array(outFrames * channels);
  let ipos = 0, rem = 0;
  for (let n = 0; n < outFrames; n++) {
    const scaled = rem * phases, row = Math.floor(scaled / L), w = Math.floor(((scaled % L) * 256) / L);
    const c0 = row * taps, c1 = c0 + taps, first = ipos - (taps / 2 - 1);
    for (let ch = 0; ch < channels; ch++) {
      let acc = 0;
      for (let k = 0; k < taps; k++) {
        const at = first + k;
        if (at < 0 || at >= frames) continue;
        const c = (rows[c0 + k] * (256 - w) + rows[c1 + k] * w + 128) >> 8;
        acc = (acc + input[at * channels + ch] * c) | 0;
      }
      acc = (acc + 8192) >> 14; out[n * channels + ch] = acc < -32768 ? -32768 : acc > 32767 ? 32767 : acc;
    }
    rem += M; while (rem >= L) { rem -= L; ipos++; }
  }
  return out;
}
if (typeof module !== 'undefined') module.exports = { soundResample };
