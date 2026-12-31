/* The Punisher for Sega Saturn: the patcher's core. It builds the Saturn disc from the patch (tools/mkpatch.py) and the
 * user's own ROM sets, with whole numbers only, so every browser gives the same bytes; each file is checked against
 * the CRC-32 the patch gives for it.
 *
 *   PunPatch.run(patchBytes, zipFiles, inflateRaw, sink, log, progress) -> { folder, files }
 *     zipFiles    File objects (punisher.zip, qsound_hle.zip, and the regional sets if the user has them)
 *     inflateRaw  async (Uint8Array) -> Uint8Array, raw DEFLATE
 *     sink        { open: async (name, size, crc32hex) -> { write: async (Uint8Array), close: async () } }
 * Needs sound_board.js, sound_resample.js and sound_make.js loaded before it.
 */
'use strict';
const PunPatch = (() => {
  const CRC = new Uint32Array(256);
  for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; CRC[n] = c >>> 0; }
  function crc32(bytes, start) { let c = start === undefined ? 0xffffffff : start; for (let i = 0; i < bytes.length; i++) c = CRC[(c ^ bytes[i]) & 0xff] ^ (c >>> 8); return c; }
  const hex8 = (c) => ((c ^ 0xffffffff) >>> 0).toString(16).padStart(8, '0');
  const crcOf = (bytes) => hex8(crc32(bytes));
  const u16 = (b, o) => b[o] | (b[o + 1] << 8), u32 = (b, o) => (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0;

  /* ---------------- the patch ---------------- */
  function parseHead(patch) {
    if (patch.length < 8 || patch[0] !== 0x50 || patch[1] !== 0x55 || patch[2] !== 0x4e || patch[3] !== 0x50) throw new Error('This is not the patch file.');
    const n = u32(patch, 4);
    return { man: JSON.parse(new TextDecoder().decode(patch.subarray(8, 8 + n))), body: patch.subarray(8 + n) };
  }

  /* ---------------- the seal: SHA-256 in counter mode, the key from the World program (tools/mkpatch.py) ---------------- */
  const K256 = new Uint32Array(64), H256 = new Uint32Array(8);
  { // the constants: 32 bits of the fraction of the cube and square roots of the first primes, with whole numbers only
    const root = (n, k) => { let lo = 0n, hi = 1n << 40n; const v = BigInt(n) << BigInt(32 * k); while (hi - lo > 1n) { const m = (lo + hi) >> 1n; if (m ** BigInt(k) <= v) lo = m; else hi = m; } return Number(lo & 0xffffffffn); };
    for (let p = 2, i = 0; i < 64; p++) { let prime = true; for (let d = 2; d * d <= p; d++) if (p % d === 0) { prime = false; break; } if (prime) { K256[i] = root(p, 3); if (i < 8) H256[i] = root(p, 2); i++; } }
  }
  const W256 = new Uint32Array(64);
  function shaBlock(h, m, o) {
    const w = W256;
    for (let i = 0; i < 16; i++) w[i] = (m[o + 4 * i] << 24) | (m[o + 4 * i + 1] << 16) | (m[o + 4 * i + 2] << 8) | m[o + 4 * i + 3];
    for (let i = 16; i < 64; i++) {
      const a = w[i - 15], b = w[i - 2];
      w[i] = (w[i - 16] + w[i - 7] + (((a >>> 7) | (a << 25)) ^ ((a >>> 18) | (a << 14)) ^ (a >>> 3)) + (((b >>> 17) | (b << 15)) ^ ((b >>> 19) | (b << 13)) ^ (b >>> 10))) | 0;
    }
    let a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7];
    for (let i = 0; i < 64; i++) {
      const t = (k + (((e >>> 6) | (e << 26)) ^ ((e >>> 11) | (e << 21)) ^ ((e >>> 25) | (e << 7))) + ((e & f) ^ (~e & g)) + K256[i] + w[i]) | 0;
      const u = ((((a >>> 2) | (a << 30)) ^ ((a >>> 13) | (a << 19)) ^ ((a >>> 22) | (a << 10))) + ((a & b) ^ (a & c) ^ (b & c))) | 0;
      k = g; g = f; f = e; e = (d + t) | 0; d = c; c = b; b = a; a = (t + u) | 0;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += k;
  }
  function sha256(bytes) {
    const n = bytes.length, m = new Uint8Array((n + 72) & ~63), h = H256.slice(), out = new Uint8Array(32), v = new DataView(m.buffer);
    m.set(bytes); m[n] = 0x80; v.setUint32(m.length - 8, Math.floor(n / 0x20000000)); v.setUint32(m.length - 4, (n * 8) >>> 0);
    for (let o = 0; o < m.length; o += 64) shaBlock(h, m, o);
    for (let i = 0; i < 8; i++) for (let k = 0; k < 4; k++) out[4 * i + k] = h[i] >>> (24 - 8 * k);
    return out;
  }
  function unseal(body, saltHex, world) {
    const label = new TextEncoder().encode('THE PUNISHER SATURN PATCH'), all = new Uint8Array(label.length + 16 + world.length), out = new Uint8Array(body.length), b = new Uint8Array(64), h = new Uint32Array(8);
    all.set(label); for (let i = 0; i < 16; i++) all[label.length + i] = parseInt(saltHex.substr(2 * i, 2), 16); all.set(world, label.length + 16);
    b.set(sha256(all)); b[36] = 0x80; b[62] = 1; b[63] = 0x20;      // each block: the key and its number, 36 bytes
    for (let at = 0, i = 0; at < body.length; at += 32, i++) {
      b[32] = i & 255; b[33] = (i >> 8) & 255; b[34] = (i >> 16) & 255; b[35] = i >>> 24; h.set(H256); shaBlock(h, b, 0);
      for (let k = 0; k < 32 && at + k < body.length; k++) out[at + k] = body[at + k] ^ (h[k >> 2] >>> (24 - 8 * (k & 3)));
    }
    return out;
  }

  /* ---------------- the ROM sets: any zip, files found by CRC-32 whatever their names ---------------- */
  async function readZips(files, man, inflateRaw, log) {
    const wanted = new Map(), found = new Map();
    for (const g of Object.keys(man.roms)) for (const r of man.roms[g]) wanted.set(r.crc32, r);
    for (const file of files) {
      const z = new Uint8Array(await file.arrayBuffer()); let end = -1;
      for (let o = z.length - 22; o >= 0 && o > z.length - 66000; o--) if (u32(z, o) === 0x06054b50) { end = o; break; }
      if (end < 0) { log(file.name + ': not a zip file, skipped.'); continue; }
      let at = u32(z, end + 16), taken = 0; const count = u16(z, end + 10);
      for (let i = 0; i < count && u32(z, at) === 0x02014b50; i++) {
        const method = u16(z, at + 10), crc = u32(z, at + 16).toString(16).padStart(8, '0'), packed = u32(z, at + 20), size = u32(z, at + 24);
        const local = u32(z, at + 42), want = wanted.get(crc);
        if (want && want.size === size && !found.has(crc) && (method === 0 || method === 8)) {
          const start = local + 30 + u16(z, local + 26) + u16(z, local + 28), raw = z.subarray(start, start + packed);
          const data = method === 0 ? raw.slice() : await inflateRaw(raw);
          if (data.length === size && crcOf(data) === crc) { found.set(crc, data); taken++; }
        }
        at += 46 + u16(z, at + 28) + u16(z, at + 30) + u16(z, at + 32);
      }
      log(file.name + ': ' + taken + ' file' + (taken === 1 ? '' : 's') + ' used.');
    }
    return found;
  }
  function group(man, found, name) {
    const out = [], missing = [];
    for (const r of man.roms[name]) { const d = found.get(r.crc32); if (d) out.push(d); else missing.push(r.name); }
    return { files: out, missing };
  }
  function swapWords(dst, at, src) { for (let i = 0; i < src.length; i += 2) { dst[at + i] = src[i + 1]; dst[at + i + 1] = src[i]; } }
  function program(files, common, japan) {
    const out = new Uint8Array(0x180000);
    if (japan) files.forEach((d, i) => swapWords(out, i * 0x80000, d));
    else files.forEach((d, i) => { const base = (i >> 1) * 0x40000 + (i & 1); for (let k = 0; k < d.length; k++) out[base + 2 * k] = d[k]; });
    swapWords(out, 0x100000, common);
    return out;
  }
  /* The 4 MiB of tiles as the disc packs them: 4 bits a pixel, (pen + 1) & 15, left pixel in the high half. */
  function graphics(g) {
    const out = new Uint8Array(0x400000);
    for (let half = 0; half < 2; half++) {
      const f = g.slice(half * 4, half * 4 + 4);
      for (let j = 0; j < 0x40000; j++) {
        for (let pair = 0; pair < 2; pair++) {
          const p0 = f[pair * 2][2 * j], p1 = f[pair * 2][2 * j + 1], p2 = f[pair * 2 + 1][2 * j], p3 = f[pair * 2 + 1][2 * j + 1];
          const o = half * 0x200000 + j * 8 + pair * 4;
          for (let b = 0; b < 4; b++) {
            const s = 7 - 2 * b, hi = ((p0 >> s) & 1) | (((p1 >> s) & 1) << 1) | (((p2 >> s) & 1) << 2) | (((p3 >> s) & 1) << 3);
            const t = s - 1, lo = ((p0 >> t) & 1) | (((p1 >> t) & 1) << 1) | (((p2 >> t) & 1) << 2) | (((p3 >> t) & 1) << 3);
            out[o + b] = (((hi + 1) & 15) << 4) | ((lo + 1) & 15);
          }
        }
      }
    }
    return out;
  }

  /* ---------------- GFX.BIN: its blocks coded again from the tokens of the patch ---------------- */
  const LBASE = [3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258];
  const LEXTRA = [0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0];
  const DEXTRA = [0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13];
  function fillGraphics(iso, at, gfx, tok) {
    const be = (o) => ((iso[o] << 24) | (iso[o + 1] << 16) | (iso[o + 2] << 8) | iso[o + 3]) >>> 0;
    const block = be(at + 4), count = be(at + 8), sets = be(at + 12), lb = be(at + 16), db = be(at + 20), per = (1 << lb) + (1 << db);
    const tab = at + 24, which = tab + 2 * per * sets, offs = which + count;
    const off = (i) => at + ((iso[offs + 3 * i] << 16) | (iso[offs + 3 * i + 1] << 8) | iso[offs + 3 * i + 2]);
    const codes = [];
    for (let k = 0; k < sets; k++) {
      const lc = new Uint16Array(288), ll = new Uint8Array(288), dc = new Uint16Array(30), dl = new Uint8Array(30);
      for (let i = 0; i < per; i++) {
        const e = (iso[tab + 2 * (per * k + i)] << 8) | iso[tab + 2 * (per * k + i) + 1], l = e & 15, s = e >> 4;
        if (!l) continue;
        if (i < (1 << lb)) { if (!ll[s]) { ll[s] = l; lc[s] = i & ((1 << l) - 1); } }
        else if (!dl[s]) { dl[s] = l; dc[s] = (i - (1 << lb)) & ((1 << l) - 1); }
      }
      codes.push({ lc, ll, dc, dl });
    }
    let q = 0;
    for (let i = 0; i < count; i++) {
      const set = iso[which + i], base = i * block, end = off(i + 1); let o = off(i);
      if (set === 255) { iso.set(gfx.subarray(base, base + block), o); continue; }
      const c = codes[set]; let acc = 0, bits = 0, pos = 0;
      const put = (v, n) => { acc |= v << bits; bits += n; while (bits >= 8) { iso[o++] = acc & 255; acc >>>= 8; bits -= 8; } };
      while (pos < block) {
        const n = tok[q++];
        for (let k = 0; k < n; k++) { const s = gfx[base + pos++]; put(c.lc[s], c.ll[s]); }
        if (n === 255 || pos >= block) continue;
        const ls = tok[q], ev = tok[q + 1], ds = tok[q + 2], dv = tok[q + 3] | (tok[q + 4] << 8); q += 5;
        put(c.lc[257 + ls], c.ll[257 + ls]); put(ev, LEXTRA[ls]); put(c.dc[ds], c.dl[ds]); put(dv, DEXTRA[ds]); pos += LBASE[ls] + ev;
      }
      if (bits) iso[o++] = acc & 255;
      if (o !== end) throw new Error('The graphics do not fit their place (block ' + i + '). Please report this.');
    }
    if (q !== tok.length) throw new Error('The graphics do not match the patch. Please report this.');
  }

  /* ---------------- REGION.BIN: tools/region_table.py ---------------- */
  function regionFile(man, world, regional) {      // regional: [[name, program]] in the order usa, japan, hispanic
    const r = man.region, out = new Uint8Array(2048), n = regional.length + 1; let o = 6;
    out.set([0x50, 0x52, 0x45, 0x47, n, r.head.length + r.tables.length]); out[o++] = 2;
    for (const [name, prog] of regional) {
      out[o++] = r.id[name];
      if (prog[0xada75] !== r.id[name]) throw new Error('The ' + name + ' set is not the expected program.');
      for (let k = 0; k < 64; k++) if (prog[r.block + r.shift[name] + k] !== world[r.block + k]) throw new Error('The ' + name + ' set is not the expected program.');
    }
    const put = (at, size, where) => {
      out[o++] = (at >>> 24) & 255; out[o++] = (at >> 16) & 255; out[o++] = (at >> 8) & 255; out[o++] = at & 255; out[o++] = size;
      for (let k = 0; k < size; k++) out[o++] = world[at + k];
      for (const [name, prog] of regional) { const w = where(name); for (let k = 0; k < size; k++) out[o++] = w === null ? world[at + k] : prog[w + k]; }
    };
    for (const [at, size, where] of r.head) put(at, size, (name) => where[name]);
    for (const [at, size] of r.tables) put(at, size, (name) => at + r.shift[name]);
    if (o > 256) throw new Error('REGION.BIN is too long.');
    return out;
  }

  /* ---------------- MODE1/2352 sectors (Redump style): sync, header, EDC, ECC ---------------- */
  const EDC = new Uint32Array(256), ECC_F = new Uint8Array(256), ECC_B = new Uint8Array(256);
  for (let i = 0; i < 256; i++) {
    let e = i; for (let k = 0; k < 8; k++) e = e & 1 ? (e >>> 1) ^ 0xD8018001 : e >>> 1; EDC[i] = e >>> 0;
    const j = ((i << 1) ^ (i & 0x80 ? 0x11D : 0)) & 0xff; ECC_F[i] = j; ECC_B[i ^ j] = i;
  }
  function eccPart(s, o, major, minor, mmult, minc, off) {
    const size = major * minor;
    for (let mj = 0; mj < major; mj++) {
      let idx = (mj >> 1) * mmult + (mj & 1), a = 0, b = 0;
      for (let mn = 0; mn < minor; mn++) { const t = s[o + 12 + idx]; idx += minc; if (idx >= size) idx -= size; a ^= t; b ^= t; a = ECC_F[a]; }
      a = ECC_B[ECC_F[a] ^ b]; s[o + off + mj] = a; s[o + off + mj + major] = a ^ b;
    }
  }
  const bcd = (v) => (Math.floor(v / 10) << 4) | (v % 10);
  function mode1Sector(s, o, lba, data, d0) {
    s.fill(0, o, o + 2352); for (let i = 1; i < 11; i++) s[o + i] = 0xff;
    const a = lba + 150, m = Math.floor(a / 4500), r = a % 4500;
    s[o + 12] = bcd(m); s[o + 13] = bcd(Math.floor(r / 75)); s[o + 14] = bcd(r % 75); s[o + 15] = 1;
    s.set(data.subarray(d0, d0 + 2048), o + 16);
    let e = 0; for (let i = 0; i < 2064; i++) e = (e >>> 8) ^ EDC[(e ^ s[o + i]) & 0xff];
    s[o + 2064] = e & 255; s[o + 2065] = (e >>> 8) & 255; s[o + 2066] = (e >>> 16) & 255; s[o + 2067] = (e >>> 24) & 255;
    eccPart(s, o, 86, 24, 2, 86, 0x81C); eccPart(s, o, 52, 43, 86, 88, 0x8C8);
  }

  /* ---------------- the whole job ---------------- */
  async function run(patch, zipFiles, inflateRaw, sink, log, progress) {
    const step = async (f, t) => { const r = progress(f, t); if (r) await r; };
    const { man, body } = parseHead(patch), title = man.title;
    await step(0, 'Reading the ROM sets');
    const found = await readZips(zipFiles, man, inflateRaw, log);
    const need = (name, what) => { const g = group(man, found, name); if (g.missing.length) throw new Error(what + ': missing ' + g.missing.join(', ') + '.'); return g.files; };
    const worldFiles = need('world', 'punisher.zip (the World set)'), common = need('common', 'punisher.zip')[0], gfxFiles = need('gfx', 'punisher.zip');
    const board = { program: need('z80', 'punisher.zip')[0], samples: null, dsp: need('dsp', 'qsound_hle.zip')[0] };
    { const q = need('samples', 'punisher.zip'); board.samples = new Uint8Array(q.length * 0x80000); q.forEach((d, i) => board.samples.set(d, i * 0x80000)); }
    const world = program(worldFiles, common, false), regional = []; let key = '';
    for (const name of ['usa', 'japan', 'hispanic']) {
      const g = group(man, found, name);
      if (!g.missing.length) { regional.push([name, program(g.files, common, name === 'japan')]); key += name[0]; }
      else if (g.files.length) log('The ' + name + ' set is not complete (missing ' + g.missing.join(', ') + '): left out.');
    }
    log('Regions on this disc: ' + (regional.length ? regional.map((r) => r[0].toUpperCase()).join(', ') + ' and ETC (World).' : 'World only (no REGION option).'));

    await step(0.01, 'Unpacking the patch');
    const all = await inflateRaw(man.seal ? unseal(body, man.seal.salt, world) : body), iso = all.subarray(0, man.iso_size), aux = (n) => all.subarray(man.aux[n][0], man.aux[n][0] + man.aux[n][1]);
    iso.set(world, man.fill.rom.at);
    for (const [dst, src, n] of man.fill.copies || []) iso.set(world.subarray(src, src + n), dst);   // the program's bytes inside our own files
    iso.set(regionFile(man, world, regional), man.fill.region.at);
    await step(0.02, 'Graphics');
    fillGraphics(iso, man.fill.gfx.at, graphics(gfxFiles), aux('gfx_tokens'));

    // the effects: every clip from the sound board, then the images
    const snd = man.fill.sound, filters = soundFilters(aux('clip_filters'), snd), runs = new Map(), clips = new Map();
    for (const k of Object.keys(snd.clips)) { const op = snd.clips[k], r = op.code + ' ' + op.packet.join(',') + ' ' + op.seconds; if (!runs.has(r)) runs.set(r, []); runs.get(r).push(k); }
    let done = 0;
    for (const keys of runs.values()) {
      const first = snd.clips[keys[0]], pcm = soundRender(board, parseInt(first.code, 16), first.packet, first.seconds, snd.boot_seconds);
      for (const k of keys) clips.set(k, soundClip(pcm, snd.clips[k], filters[snd.clips[k].word]));
      done++; await step(0.03 + 0.17 * done / runs.size, 'Sound effects ' + done + ' / ' + runs.size);
    }
    for (const im of snd.images) {
      for (const [dst, bytes, k] of im.clips) { const d = clips.get(k); if (d.length !== bytes) throw new Error(im.name + ' does not match. Please report this.'); iso.set(new Uint8Array(d.buffer), im.at + dst); }
      if (crcOf(iso.subarray(im.at, im.at + im.size)) !== im.crc32) throw new Error(im.name + ' does not match (CRC-32). Please report this.');
    }
    log('Sound effects OK (' + snd.images.length + ' files).');

    const files = [], name = (t) => title + ' (' + t + ').bin';
    { // Track 01: MODE1/2352
      const exp = man.out['Track 01'][key], w = await sink.open(name('Track 01'), exp.size, exp.crc32), n = iso.length / 2048, CH = 1024;
      let crc = 0xffffffff;
      for (let l = 0; l < n; l += CH) {
        const m = Math.min(CH, n - l), buf = new Uint8Array(m * 2352);
        for (let i = 0; i < m; i++) mode1Sector(buf, i * 2352, l + i, iso, (l + i) * 2048);
        crc = crc32(buf, crc); await w.write(buf); await step(0.2 + 0.02 * l / n, 'Writing Track 01');
      }
      await w.close();
      if (hex8(crc) !== exp.crc32) throw new Error('Track 01 does not match (CRC-32). Please report this.');
      files.push('Track 01'); log('Track 01 OK.');
    }
    // the music: each track from the sound board, with its 2-second pregap of silence at the front
    const tr = man.tracks, filter = aux('track_filter'), total = tr.list.reduce((t, x) => t + x.board_seconds, 0); let sofar = 0;
    for (const t of tr.list) {
      const tn = 'Track ' + String(t.track).padStart(2, '0'), exp = man.out[tn];
      await step(0.22 + 0.78 * sofar / total, 'Music: ' + tn + ' of ' + (tr.list.length + 1));
      const pcm = soundRender(board, parseInt(t.code, 16), t.packet, t.board_seconds, tr.boot_seconds);
      const data = soundTrack(soundResample(filter, pcm, 2), t, tr.gain), gap = new Uint8Array(150 * 2352);
      const crc = hex8(crc32(data, crc32(gap)));
      if (data.length + gap.length !== exp.size || crc !== exp.crc32) throw new Error(tn + ' does not match (CRC-32). Please report this.');
      const w = await sink.open(name(tn), exp.size, exp.crc32); await w.write(gap); await w.write(data); await w.close();
      files.push(tn); sofar += t.board_seconds;
    }
    log('Music OK (' + tr.list.length + ' tracks).');
    let cue = '';
    for (const tn of files) {
      const n = tn.slice(6);
      cue += 'FILE "' + name(tn) + '" BINARY\r\n';
      cue += n === '01' ? '  TRACK 01 MODE1/2352\r\n    INDEX 01 00:00:00\r\n' : '  TRACK ' + n + ' AUDIO\r\n    INDEX 00 00:00:00\r\n    INDEX 01 00:02:00\r\n';
    }
    const cb = new TextEncoder().encode(cue), cw = await sink.open(title + '.cue', cb.length, crcOf(cb)); await cw.write(cb); await cw.close();
    await step(1, 'Done');
    return { folder: title, files: files.map(name).concat([title + '.cue']), regions: key };
  }
  return { sha256, unseal, crc32, hex8, crcOf, parseHead, readZips, program, graphics, fillGraphics, regionFile, mode1Sector, run };
})();
if (typeof module !== 'undefined') module.exports = PunPatch;
