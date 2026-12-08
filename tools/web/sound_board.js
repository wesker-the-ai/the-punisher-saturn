/* The arcade's sound board on its own, with integer arithmetic only: the same as tools/host/sound_board.c,
 * statement by statement, so that both give the same samples bit for bit.
 *
 * The chip follows MAME's high-level model (src/devices/sound/qsoundhle.cpp, BSD-3-Clause, superctr and
 * Valley Bell) and the decryption MAME's kabuki.cpp; both read from the user's own files.
 *
 *   const board = soundBoard(programBytes, sampleBytes, dspBytes);   // Uint8Array each
 *   board.run(seconds); board.send(code, bytes9orNull); board.record(true); board.take() -> Int16Array (stereo)
 */
'use strict';
function soundBoard(program, sampleFile, dspFile) {
  const s16 = (v) => (v << 16) >> 16, s8 = (v) => (v << 24) >> 24;
  const clamp = (v, lo, hi) => (v < lo ? lo : v > hi ? hi : v);

  /* ---------------------------------------------------------------- QSound */
  const DATA_PAN_TAB = 0x110, DATA_ADPCM_TAB = 0x9dc, DATA_FILTER_TAB = 0xd53, STATE_INIT2 = 0x61a, STATE_REFRESH1 = 0x039, STATE_REFRESH2 = 0x04f,
    STATE_NORMAL1 = 0x314, STATE_NORMAL2 = 0x6b2, PAN_TABLE_DRY = 0, PAN_TABLE_WET = 98, PAN_TABLE_CH_OFFSET = 196, FILTER_ENTRY_SIZE = 95,
    DELAY_BASE_OFFSET = 0x554, DELAY_BASE_OFFSET2 = 0x53c;
  const dspRom = new Uint16Array(0x1000);
  for (let i = 0; i < 0x1000; i++) dspRom[i] = dspFile[2 * i] | (dspFile[2 * i + 1] << 8);
  let samplesMask = 1;
  while (samplesMask < sampleFile.length) samplesMask *= 2;
  const samples = new Uint8Array(samplesMask); samples.set(sampleFile); samplesMask--;
  const dsp = (a) => dspRom[a & 0xfff];
  const readSample = (bank, address) => s16(samples[((((bank & 0x7fff) << 16) | address) >>> 0) & samplesMask] << 8);
  const newVoice = () => ({ bank: 0, addr: 0, phase: 0, rate: 0, loop_len: 0, end_addr: 0, volume: 0, echo: 0 });
  const newAdpcm = () => ({ start_addr: 0, end_addr: 0, bank: 0, volume: 0, flag: 0, cur_vol: 0, step_size: 0, cur_addr: 0 });
  const newFir = () => ({ tap_count: 0, delay_pos: 0, table_pos: 0, taps: new Int16Array(95), delay_line: new Int16Array(95) });
  const newDelay = () => ({ delay: 0, volume: 0, write_pos: 0, read_pos: 0, delay_line: new Int16Array(51) });
  const newEcho = () => ({ end_pos: 0, feedback: 0, length: 0, last_sample: 0, delay_line: new Int16Array(1024), delay_pos: 0 });
  const q = { voice: [], adpcm: [], voice_pan: new Uint16Array(19), voice_output: new Int16Array(19), echo: newEcho(), filter: [newFir(), newFir()],
    alt_filter: [newFir(), newFir()], wet: [newDelay(), newDelay()], dry: [newDelay(), newDelay()], state: 0, next_state: 0, delay_update: 0,
    state_counter: 0, ready_flag: 0, data_latch: 0, out: [0, 0] };
  for (let i = 0; i < 16; i++) q.voice.push(newVoice());
  for (let i = 0; i < 3; i++) q.adpcm.push(newAdpcm());
  function qWrite(reg, data) {              /* the register map */
    const u = data & 0xffff, s = s16(data);
    if (reg < 0x80) {
      const i = reg >> 3, v = q.voice[i];
      switch (reg & 7) {
        case 0: q.voice[(i + 1) % 16].bank = u; break; case 1: v.addr = s; break; case 2: v.rate = u; break; case 3: v.phase = u; break;
        case 4: v.loop_len = s; break; case 5: v.end_addr = s; break; case 6: v.volume = s; break; default: break;
      }
    } else if (reg < 0x90) q.voice_pan[reg - 0x80] = u;
    else if (reg < 0x93) q.voice_pan[16 + reg - 0x90] = u;
    else if (reg === 0x93) q.echo.feedback = s;
    else if (reg >= 0xba && reg < 0xca) q.voice[reg - 0xba].echo = s;
    else if (reg >= 0xca && reg < 0xd6) {
      const a = q.adpcm[(reg - 0xca) >> 2];
      switch ((reg - 0xca) & 3) { case 0: a.start_addr = u; break; case 1: a.end_addr = u; break; case 2: a.bank = u; break; default: a.volume = s; }
    } else if (reg >= 0xd6 && reg < 0xd9) q.adpcm[reg - 0xd6].flag = u;
    else if (reg === 0xd9) q.echo.end_pos = u;
    else if (reg === 0xe2) q.delay_update = u;
    else if (reg === 0xe3) q.next_state = u;
    else if (reg >= 0xda && reg <= 0xe7) {
      switch (reg) {
        case 0xda: q.filter[0].table_pos = u; break; case 0xdc: q.filter[1].table_pos = u; break;
        case 0xdb: q.alt_filter[0].table_pos = u; break; case 0xdd: q.alt_filter[1].table_pos = u; break;
        case 0xde: q.wet[0].delay = s; break; case 0xe0: q.wet[1].delay = s; break; case 0xdf: q.dry[0].delay = s; break; case 0xe1: q.dry[1].delay = s; break;
        case 0xe4: q.wet[0].volume = s; break; case 0xe6: q.wet[1].volume = s; break; case 0xe5: q.dry[0].volume = s; break; case 0xe7: q.dry[1].volume = s; break;
        default: break;
      }
    }
  }
  function qInit() {
    const mode = q.state === STATE_INIT2;
    if (q.state_counter >= 2) { q.state_counter = 0; q.state = q.next_state; return; }
    if (q.state_counter === 1) { q.state_counter++; return; }
    for (let i = 0; i < 16; i++) q.voice[i] = newVoice();
    for (let i = 0; i < 3; i++) q.adpcm[i] = newAdpcm();
    q.filter = [newFir(), newFir()]; q.alt_filter = [newFir(), newFir()]; q.wet = [newDelay(), newDelay()]; q.dry = [newDelay(), newDelay()]; q.echo = newEcho();
    for (let i = 0; i < 19; i++) { q.voice_pan[i] = DATA_PAN_TAB + 0x10; q.voice_output[i] = 0; }
    for (let i = 0; i < 16; i++) q.voice[i].bank = 0x8000;
    for (let i = 0; i < 3; i++) q.adpcm[i].bank = 0x8000;
    if (!mode) {
      q.wet[0].delay = 0; q.dry[0].delay = 46; q.wet[1].delay = 0; q.dry[1].delay = 48;
      q.filter[0].table_pos = DATA_FILTER_TAB + FILTER_ENTRY_SIZE * 1; q.filter[1].table_pos = DATA_FILTER_TAB + FILTER_ENTRY_SIZE * 2;
      q.echo.end_pos = DELAY_BASE_OFFSET + 6; q.next_state = STATE_REFRESH1;
    } else {
      q.wet[0].delay = 1; q.dry[0].delay = 0; q.wet[1].delay = 0; q.dry[1].delay = 0;
      q.filter[0].table_pos = 0xf73; q.filter[1].table_pos = 0xfa4; q.alt_filter[0].table_pos = 0xf73; q.alt_filter[1].table_pos = 0xfa4;
      q.echo.end_pos = DELAY_BASE_OFFSET2 + 6; q.next_state = STATE_REFRESH2;
    }
    q.wet[0].volume = q.dry[0].volume = q.wet[1].volume = q.dry[1].volume = 0x3fff;
    q.delay_update = 1; q.ready_flag = 0; q.state_counter = 1;
  }
  let echoInput = 0;
  function voiceUpdate(v) {
    const output = s16((v.volume * readSample(v.bank, v.addr & 0xffff)) >> 14);
    echoInput = (echoInput + ((output * v.echo) << 2)) | 0;
    let np = (v.rate + ((v.addr << 12) | (v.phase >> 4))) | 0;
    if ((np >> 12) >= v.end_addr) np = (np - (v.loop_len << 12)) | 0;
    np = clamp(np, -0x8000000, 0x7FFFFFF);
    v.addr = s16(np >> 12); v.phase = (np << 4) & 0xffff;
    return output;
  }
  function adpcmUpdate(a, curr, nibble) {
    let step;
    if (!nibble) {
      if (a.cur_addr === a.end_addr) a.cur_vol = 0;
      if (a.flag) { curr = 0; a.flag = 0; a.step_size = 10; a.cur_vol = a.volume; a.cur_addr = a.start_addr; }
      step = s8(readSample(a.bank, a.cur_addr) >> 8);
    } else { step = s8(readSample(a.bank, a.cur_addr) >> 4); a.cur_addr = (a.cur_addr + 1) & 0xffff; }
    step >>= 4;
    let delta = ((1 + Math.abs(step << 1)) * a.step_size) >> 1;
    if (step <= 0) delta = -delta;
    delta += curr; delta = clamp(delta, -32768, 32767);
    a.step_size = s16((dsp((DATA_ADPCM_TAB + 8 + step) & 0xffff) * a.step_size) >> 6);
    a.step_size = clamp(a.step_size, 1, 2000);
    return s16((delta * a.cur_vol) >> 16);
  }
  function echoApply(e, input) {
    let old = e.delay_line[e.delay_pos];
    const last = e.last_sample;
    e.last_sample = old; old = (old + last) >> 1;
    const fresh = (input + ((old * e.feedback) << 2)) | 0;
    e.delay_line[e.delay_pos++] = fresh >> 16;
    if (e.delay_pos >= e.length) e.delay_pos = 0;
    return s16(old);
  }
  function firApply(f, input) {
    let output = 0, tap = 0;
    const n = f.tap_count - 1, taps = f.taps, line = f.delay_line;
    let pos = f.delay_pos;
    for (; tap < n; tap++) {
      output = (output - ((taps[tap] * line[pos++]) << 2)) | 0;
      if (pos >= n) pos = 0;
    }
    output = (output - ((taps[tap] * input) << 2)) | 0;
    line[pos++] = input;
    if (pos >= n) pos = 0;
    f.delay_pos = pos;
    return output;
  }
  function delayApply(d, input) {
    d.delay_line[d.write_pos++] = input >> 16; if (d.write_pos >= 51) d.write_pos = 0;
    const output = d.delay_line[d.read_pos++] * d.volume; if (d.read_pos >= 51) d.read_pos = 0;
    return output;
  }
  function delayUpdate(d) { const n = s16((d.write_pos - d.delay) % 51); d.read_pos = n < 0 ? n + 51 : n; }
  function qNormal() {
    q.ready_flag = 0x80;
    q.echo.length = s16(q.echo.end_pos - (q.state === STATE_NORMAL2 ? DELAY_BASE_OFFSET2 : DELAY_BASE_OFFSET));
    q.echo.length = clamp(q.echo.length, 0, 1024);
    echoInput = 0;
    for (let i = 0; i < 16; i++) q.voice_output[i] = voiceUpdate(q.voice[i]);
    const av = q.state_counter % 3;
    q.voice_output[16 + av] = adpcmUpdate(q.adpcm[av], q.voice_output[16 + av], (q.state_counter / 3) | 0);
    const echoOutput = echoApply(q.echo, echoInput);
    for (let ch = 0; ch < 2; ch++) {
      let wet = ch === 1 ? echoOutput << 14 : 0, dry = ch === 0 ? echoOutput << 14 : 0;
      for (let i = 0; i < 19; i++) {
        const pan = (q.voice_pan[i] + ch * PAN_TABLE_CH_OFFSET) & 0xffff, o = q.voice_output[i];
        dry = (dry - o * s16(dsp((pan + PAN_TABLE_DRY) & 0xffff))) | 0;
        wet = (wet - o * s16(dsp((pan + PAN_TABLE_WET) & 0xffff))) | 0;
      }
      dry = clamp(dry, -0x1fffffff, 0x1fffffff) << 2; wet = clamp(wet, -0x1fffffff, 0x1fffffff) << 2;
      wet = firApply(q.filter[ch], s16(wet >> 16));
      if (q.state === STATE_NORMAL2) dry = firApply(q.alt_filter[ch], s16(dry >> 16));
      let output = (delayApply(q.wet[ch], wet) + delayApply(q.dry[ch], dry)) | 0;
      output = (output + 0x2000) & ~0x3fff;
      q.out[ch] = clamp(output >> 14, -0x7fff, 0x7fff);
      if (q.delay_update) { delayUpdate(q.wet[ch]); delayUpdate(q.dry[ch]); }
    }
    q.delay_update = 0;
    if (++q.state_counter > 5) { q.state_counter = 0; q.state = q.next_state; }
  }
  function qSample() {
    switch (q.state) {
      case STATE_REFRESH1:
        for (let ch = 0; ch < 2; ch++) { const f = q.filter[ch]; f.delay_pos = 0; f.tap_count = 95; for (let i = 0; i < 95; i++) f.taps[i] = dsp((f.table_pos + i) & 0xffff); }
        q.state = q.next_state = STATE_NORMAL1; break;
      case STATE_REFRESH2:
        for (let ch = 0; ch < 2; ch++) {
          const f = q.filter[ch], g = q.alt_filter[ch];
          f.delay_pos = 0; f.tap_count = 45; for (let i = 0; i < 45; i++) f.taps[i] = dsp((f.table_pos + i) & 0xffff);
          g.delay_pos = 0; g.tap_count = 44; for (let i = 0; i < 44; i++) g.taps[i] = dsp((g.table_pos + i) & 0xffff);
        }
        q.state = q.next_state = STATE_NORMAL2; break;
      case STATE_NORMAL1: case STATE_NORMAL2: qNormal(); break;
      default: qInit(); break;
    }
  }

  /* ---------------------------------------------------------------- the board */
  const romOp = new Uint8Array(0x8000), romData = new Uint8Array(0x8000), romFile = new Uint8Array(0x20000); romFile.set(program.subarray(0, 0x20000));
  const ram1 = new Uint8Array(0x1000), ram2 = new Uint8Array(0x1000);
  let bank = 0, now = 0, sampled = 0, recording = false, writes = 0;   /* now in 1/120 000 000 s: a Z80 cycle is 15, a sample 4992 */
  let chunks = [], chunk = new Int16Array(1 << 16), filled = 0, trace = null;
  function qRun() {
    while (sampled + 4992 <= now) {
      qSample(); sampled += 4992;
      if (recording) {
        chunk[filled++] = q.out[0]; chunk[filled++] = q.out[1];
        if (filled === chunk.length) { chunks.push(chunk); chunk = new Int16Array(1 << 16); filled = 0; }
      }
    }
  }
  function rb(a) {
    if (a < 0x8000) return romData[a];
    if (a < 0xc000) return romFile[0x8000 + bank * 0x4000 + (a - 0x8000)];
    if (a < 0xd000) return ram1[a - 0xc000];
    if (a === 0xd007) { qRun(); return q.ready_flag; }
    if (a >= 0xf000) return ram2[a - 0xf000];
    return 0xff;
  }
  const rop = (a) => (a < 0x8000 ? romOp[a] : rb(a));
  function wb(a, v) {
    if (a >= 0xc000 && a < 0xd000) ram1[a - 0xc000] = v;
    else if (a >= 0xf000) ram2[a - 0xf000] = v;
    else if (a === 0xd000) q.data_latch = (q.data_latch & 0x00ff) | (v << 8);
    else if (a === 0xd001) q.data_latch = (q.data_latch & 0xff00) | v;
    else if (a === 0xd002) { qRun(); qWrite(v, q.data_latch); q.ready_flag = 0; writes++; if (trace) trace.push(v, q.data_latch); }
    else if (a === 0xd003) bank = v & 0x0f;
  }
  /* Kabuki (MAME's kabuki.cpp), The Punisher's keys */
  function bitswap1(src, key, select) {
    if (select & (1 << ((key >> 0) & 7))) src = (src & 0xfc) | ((src & 0x01) << 1) | ((src & 0x02) >> 1);
    if (select & (1 << ((key >> 4) & 7))) src = (src & 0xf3) | ((src & 0x04) << 1) | ((src & 0x08) >> 1);
    if (select & (1 << ((key >> 8) & 7))) src = (src & 0xcf) | ((src & 0x10) << 1) | ((src & 0x20) >> 1);
    if (select & (1 << ((key >> 12) & 7))) src = (src & 0x3f) | ((src & 0x40) << 1) | ((src & 0x80) >> 1);
    return src;
  }
  function bitswap2(src, key, select) {
    if (select & (1 << ((key >> 12) & 7))) src = (src & 0xfc) | ((src & 0x01) << 1) | ((src & 0x02) >> 1);
    if (select & (1 << ((key >> 8) & 7))) src = (src & 0xf3) | ((src & 0x04) << 1) | ((src & 0x08) >> 1);
    if (select & (1 << ((key >> 4) & 7))) src = (src & 0xcf) | ((src & 0x10) << 1) | ((src & 0x20) >> 1);
    if (select & (1 << ((key >> 0) & 7))) src = (src & 0x3f) | ((src & 0x40) << 1) | ((src & 0x80) >> 1);
    return src;
  }
  function bytedecode(src, k1, k2, xorKey, select) {
    src = bitswap1(src, k1 & 0xffff, select & 0xff); src = ((src & 0x7f) << 1) | ((src & 0x80) >> 7);
    src = bitswap2(src, k1 >> 16, select & 0xff); src ^= xorKey; src = ((src & 0x7f) << 1) | ((src & 0x80) >> 7);
    src = bitswap2(src, k2 & 0xffff, select >> 8); src = ((src & 0x7f) << 1) | ((src & 0x80) >> 7);
    src = bitswap1(src, k2 >> 16, select >> 8); return src;
  }
  for (let a = 0; a < 0x8000; a++) {
    romOp[a] = bytedecode(romFile[a], 0x67452103, 0x75316024, 0x22, a + 0x2222);
    romData[a] = bytedecode(romFile[a], 0x67452103, 0x75316024, 0x22, (a ^ 0x1fc0) + 0x2222 + 1);
  }

  /* ---------------------------------------------------------------- Z80 */
  const FC = 1, FN = 2, FP = 4, FX = 8, FH = 16, FY = 32, FZ = 64, FS = 128;
  const R8 = new Uint8Array(8).fill(0xff), alt = new Uint8Array(8);   /* B C D E H L F A */
  let IX = 0, IY = 0, SP = 0xffff, PC = 0, I = 0, Rr = 0, iff1 = 0, iff2 = 0, im = 0, halted = 0, eiWait = 0, irqLine = 0;
  const szp = new Uint8Array(256);
  for (let i = 0; i < 256; i++) { let par = 0; for (let b = 0; b < 8; b++) par ^= (i >> b) & 1; szp[i] = (i & 0xa8) | (i ? 0 : FZ) | (par ? 0 : FP); }
  const BC = () => (R8[0] << 8) | R8[1], DE = () => (R8[2] << 8) | R8[3], HL = () => (R8[4] << 8) | R8[5];
  const sBC = (v) => { R8[0] = v >> 8; R8[1] = v; }, sDE = (v) => { R8[2] = v >> 8; R8[3] = v; }, sHL = (v) => { R8[4] = v >> 8; R8[5] = v; };
  const arg = () => { const v = rb(PC); PC = (PC + 1) & 0xffff; return v; };
  const arg16 = () => { const l = arg(); return l | (arg() << 8); };
  const fetch = () => { Rr = (Rr & 0x80) | ((Rr + 1) & 0x7f); const v = rop(PC); PC = (PC + 1) & 0xffff; return v; };
  const r16 = (a) => rb(a) | (rb((a + 1) & 0xffff) << 8);
  const w16 = (a, v) => { wb(a, v & 0xff); wb((a + 1) & 0xffff, (v >> 8) & 0xff); };
  const push = (v) => { SP = (SP - 2) & 0xffff; w16(SP, v); };
  const pop = () => { const v = r16(SP); SP = (SP + 2) & 0xffff; return v; };
  function add8(v, c) { const A = R8[7], r = A + v + c; R8[6] = (r & 0xa8) | ((r & 0xff) ? 0 : FZ) | ((A ^ v ^ r) & FH) | ((((A ^ ~v) & (A ^ r)) & 0x80) ? FP : 0) | ((r >> 8) & 0xff); R8[7] = r; }
  function sub8(v, c, keep) {
    const A = R8[7], r = (A - v - c) >>> 0;
    let f = (r & 0x80) | ((r & 0xff) ? 0 : FZ) | ((A ^ v ^ r) & FH) | ((((A ^ v) & (A ^ r)) & 0x80) ? FP : 0) | FN | ((r >>> 8) & 1);
    if (keep) f |= v & 0x28; else { f |= r & 0x28; R8[7] = r; }
    R8[6] = f;
  }
  function alu(y, v) {
    switch (y) {
      case 0: add8(v, 0); break; case 1: add8(v, R8[6] & FC); break; case 2: sub8(v, 0, 0); break; case 3: sub8(v, R8[6] & FC, 0); break;
      case 4: R8[7] &= v; R8[6] = szp[R8[7]] | FH; break; case 5: R8[7] ^= v; R8[6] = szp[R8[7]]; break; case 6: R8[7] |= v; R8[6] = szp[R8[7]]; break;
      default: sub8(v, 0, 1);
    }
  }
  function inc8(v) { v = (v + 1) & 0xff; R8[6] = (R8[6] & FC) | (v & 0xa8) | (v ? 0 : FZ) | ((v & 15) ? 0 : FH) | (v === 0x80 ? FP : 0); return v; }
  function dec8(v) { v = (v - 1) & 0xff; R8[6] = (R8[6] & FC) | FN | (v & 0xa8) | (v ? 0 : FZ) | ((v & 15) === 15 ? FH : 0) | (v === 0x7f ? FP : 0); return v; }
  function add16(a, b) { const r = a + b; R8[6] = (R8[6] & (FS | FZ | FP)) | ((r >> 8) & 0x28) | (((a ^ b ^ r) >> 8) & FH) | ((r >> 16) & 0xff); return r & 0xffff; }
  function rot(y, v) {
    let c = R8[6] & FC, r;
    switch (y) {
      case 0: r = ((v << 1) | (v >> 7)) & 0xff; c = v >> 7; break; case 1: r = ((v >> 1) | (v << 7)) & 0xff; c = v & 1; break;
      case 2: r = ((v << 1) | c) & 0xff; c = v >> 7; break; case 3: r = ((v >> 1) | (c << 7)) & 0xff; c = v & 1; break;
      case 4: r = (v << 1) & 0xff; c = v >> 7; break; case 5: r = (v >> 1) | (v & 0x80); c = v & 1; break;
      case 6: r = ((v << 1) | 1) & 0xff; c = v >> 7; break; default: r = v >> 1; c = v & 1;
    }
    R8[6] = szp[r] | c; return r;
  }
  function cond(y) {
    const F = R8[6];
    switch (y) { case 0: return !(F & FZ); case 1: return F & FZ; case 2: return !(F & FC); case 3: return F & FC; case 4: return !(F & FP); case 5: return F & FP; case 6: return !(F & FS); default: return F & FS; }
  }
  const cyc = new Uint8Array([
    4, 10, 7, 6, 4, 4, 7, 4, 4, 11, 7, 6, 4, 4, 7, 4, 8, 10, 7, 6, 4, 4, 7, 4, 12, 11, 7, 6, 4, 4, 7, 4, 7, 10, 16, 6, 4, 4, 7, 4, 7, 11, 16, 6, 4, 4, 7, 4, 7, 10, 13, 6, 11, 11, 10, 4, 7, 11, 13, 6, 4, 4, 7, 4,
    4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4, 7, 7, 7, 7, 7, 7, 4, 7, 4, 4, 4, 4, 4, 4, 7, 4,
    4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,
    5, 10, 10, 10, 10, 11, 7, 11, 5, 10, 10, 0, 10, 17, 7, 11, 5, 10, 10, 11, 10, 11, 7, 11, 5, 4, 10, 11, 10, 0, 7, 11, 5, 10, 10, 19, 10, 11, 7, 11, 5, 4, 10, 4, 10, 0, 7, 11, 5, 10, 10, 4, 10, 11, 7, 11, 5, 6, 10, 4, 10, 0, 7, 11]);
  const portIn = () => 0xff, portOut = () => {};
  function cb(mode, xy) {                   /* mode 0: plain; else (IX/IY+d), displacement already taken */
    const op = mode ? arg() : fetch(), x = op >> 6, y = (op >> 3) & 7, z = op & 7, a = mode ? xy : HL(), mem = mode || z === 6;
    let v = mem ? rb(a) : R8[z];
    if (x === 1) {
      R8[6] = (R8[6] & FC) | FH | (szp[v & (1 << y)] & ~FP) | ((v & (1 << y)) ? 0 : (FZ | FP)) | (mem ? (a >> 8) & 0x28 : v & 0x28);
      if (v & (1 << y)) R8[6] &= ~FZ;
      return mode ? 20 : mem ? 12 : 8;
    }
    if (x === 0) v = rot(y, v); else if (x === 2) v &= ~(1 << y) & 0xff; else v |= 1 << y;
    if (mem) wb(a, v);
    if (!mem || (mode && z !== 6)) R8[z] = v;
    return mode ? 23 : mem ? 15 : 8;
  }
  function ed() {
    const op = fetch(), y = (op >> 3) & 7, p = y >> 1;
    let v, r;
    switch (op) {
      case 0x40: case 0x48: case 0x50: case 0x58: case 0x60: case 0x68: case 0x70: case 0x78: v = portIn(); if (y !== 6) R8[y] = v; R8[6] = (R8[6] & FC) | szp[v]; return 12;
      case 0x41: case 0x49: case 0x51: case 0x59: case 0x61: case 0x69: case 0x71: case 0x79: portOut(); return 12;
      case 0x42: case 0x52: case 0x62: case 0x72: case 0x4a: case 0x5a: case 0x6a: case 0x7a: {
        const h = HL(), o = p === 0 ? BC() : p === 1 ? DE() : p === 2 ? h : SP, c = R8[6] & FC;
        if (op & 8) { r = h + o + c; R8[6] = ((r >> 8) & 0xa8) | ((r & 0xffff) ? 0 : FZ) | (((h ^ o ^ r) >> 8) & FH) | ((((h ^ ~o) & (h ^ r)) & 0x8000) ? FP : 0) | ((r >> 16) & 0xff); }
        else { r = (h - o - c) >>> 0; R8[6] = ((r >>> 8) & 0xa8) | ((r & 0xffff) ? 0 : FZ) | (((h ^ o ^ r) >>> 8) & FH) | ((((h ^ o) & (h ^ r)) & 0x8000) ? FP : 0) | FN | ((r >>> 16) & 1); }
        sHL(r & 0xffff); return 15; }
      case 0x43: w16(arg16(), BC()); return 20; case 0x53: w16(arg16(), DE()); return 20; case 0x63: w16(arg16(), HL()); return 20; case 0x73: w16(arg16(), SP); return 20;
      case 0x4b: sBC(r16(arg16())); return 20; case 0x5b: sDE(r16(arg16())); return 20; case 0x6b: sHL(r16(arg16())); return 20; case 0x7b: SP = r16(arg16()); return 20;
      case 0x44: case 0x4c: case 0x54: case 0x5c: case 0x64: case 0x6c: case 0x74: case 0x7c: v = R8[7]; R8[7] = 0; sub8(v, 0, 0); return 8;
      case 0x45: case 0x4d: case 0x55: case 0x5d: case 0x65: case 0x6d: case 0x75: case 0x7d: PC = pop(); iff1 = iff2; return 14;
      case 0x46: case 0x4e: case 0x66: case 0x6e: im = 0; return 8; case 0x56: case 0x76: im = 1; return 8; case 0x5e: case 0x7e: im = 2; return 8;
      case 0x47: I = R8[7]; return 9; case 0x4f: Rr = R8[7]; return 9;
      case 0x57: R8[7] = I; R8[6] = (R8[6] & FC) | (szp[R8[7]] & ~FP) | (iff2 ? FP : 0); return 9;
      case 0x5f: R8[7] = Rr; R8[6] = (R8[6] & FC) | (szp[R8[7]] & ~FP) | (iff2 ? FP : 0); return 9;
      case 0x67: v = rb(HL()); wb(HL(), ((v >> 4) | (R8[7] << 4)) & 0xff); R8[7] = (R8[7] & 0xf0) | (v & 15); R8[6] = (R8[6] & FC) | szp[R8[7]]; return 18;
      case 0x6f: v = rb(HL()); wb(HL(), ((v << 4) | (R8[7] & 15)) & 0xff); R8[7] = (R8[7] & 0xf0) | (v >> 4); R8[6] = (R8[6] & FC) | szp[R8[7]]; return 18;
      case 0xa0: case 0xa8: case 0xb0: case 0xb8: {       /* LDI LDD LDIR LDDR */
        const d = (op & 8) ? -1 : 1; v = rb(HL()); wb(DE(), v); sHL((HL() + d) & 0xffff); sDE((DE() + d) & 0xffff); sBC((BC() - 1) & 0xffff); v = (v + R8[7]) & 0xff;
        R8[6] = (R8[6] & (FS | FZ | FC)) | (v & FX) | ((v & 2) ? FY : 0) | (BC() ? FP : 0);
        if ((op & 0x10) && BC()) { PC = (PC - 2) & 0xffff; return 21; } return 16; }
      case 0xa1: case 0xa9: case 0xb1: case 0xb9: {       /* CPI CPD CPIR CPDR */
        const d = (op & 8) ? -1 : 1, c = R8[6] & FC; v = rb(HL()); const res = (R8[7] - v) & 0xff; sHL((HL() + d) & 0xffff); sBC((BC() - 1) & 0xffff);
        R8[6] = c | FN | (res & FS) | (res ? 0 : FZ) | ((R8[7] ^ v ^ res) & FH) | (BC() ? FP : 0);
        { const n = (res - ((R8[6] & FH) ? 1 : 0)) & 0xff; R8[6] |= (n & FX) | ((n & 2) ? FY : 0); }
        if ((op & 0x10) && BC() && res) { PC = (PC - 2) & 0xffff; return 21; } return 16; }
      case 0xa2: case 0xaa: case 0xb2: case 0xba: { const d = (op & 8) ? -1 : 1; wb(HL(), portIn()); sHL((HL() + d) & 0xffff); R8[0]--; R8[6] = (R8[6] & FC) | FN | (R8[0] ? 0 : FZ); if ((op & 0x10) && R8[0]) { PC = (PC - 2) & 0xffff; return 21; } return 16; }
      case 0xa3: case 0xab: case 0xb3: case 0xbb: { const d = (op & 8) ? -1 : 1; rb(HL()); portOut(); sHL((HL() + d) & 0xffff); R8[0]--; R8[6] = (R8[6] & FC) | FN | (R8[0] ? 0 : FZ); if ((op & 0x10) && R8[0]) { PC = (PC - 2) & 0xffff; return 21; } return 16; }
      default: return 8;
    }
  }
  function step() {
    let mode = 0, extra = 0, op;
    if (irqLine && iff1 && !eiWait) {
      halted = 0; iff1 = iff2 = 0; irqLine = 0; Rr = (Rr & 0x80) | ((Rr + 1) & 0x7f);
      if (im === 2) { push(PC); PC = r16((I << 8) | 0xff); return 19; }
      push(PC); PC = 0x38; return 13;
    }
    eiWait = 0;
    if (halted) return 4;
    for (;;) {
      op = fetch();
      if (op === 0xdd) { mode = 1; extra += 4; continue; }
      if (op === 0xfd) { mode = 2; extra += 4; continue; }
      break;
    }
    const x = op >> 6, y = (op >> 3) & 7, z = op & 7, p = y >> 1, t = cyc[op] + extra;
    const xy = () => (mode === 1 ? IX : IY), setXY = (v) => { if (mode === 1) IX = v & 0xffff; else IY = v & 0xffff; };
    const hl = mode ? xy() : HL();
    const setHL = (v) => { if (mode) setXY(v); else sHL(v & 0xffff); };
    const EA = () => (mode ? (xy() + s8(arg())) & 0xffff : HL());
    const get8x = (i) => (i === 4 && mode ? xy() >> 8 : i === 5 && mode ? xy() & 0xff : R8[i]);
    const set8x = (i, v) => { if (i === 4 && mode) setXY((xy() & 0xff) | ((v & 0xff) << 8)); else if (i === 5 && mode) setXY((xy() & 0xff00) | (v & 0xff)); else R8[i] = v; };
    let a, v, v16;
    if (x === 1) {
      if (op === 0x76) { halted = 1; return t; }
      if (z === 6) { a = EA(); R8[y] = rb(a); return t + (mode ? 8 : 0); }
      if (y === 6) { a = EA(); wb(a, R8[z]); return t + (mode ? 8 : 0); }
      v = get8x(z); set8x(y, v); return t;
    }
    if (x === 2) {
      if (z === 6) { a = EA(); alu(y, rb(a)); return t + (mode ? 8 : 0); }
      alu(y, get8x(z)); return t;
    }
    if (x === 0) switch (z) {
      case 0:
        if (y === 0) return t;
        if (y === 1) { const s0 = R8[7], s1 = R8[6]; R8[7] = alt[7]; R8[6] = alt[6]; alt[7] = s0; alt[6] = s1; return t; }
        if (y === 2) { const d = s8(arg()); R8[0]--; if (R8[0]) { PC = (PC + d) & 0xffff; return 13; } return 8; }
        if (y === 3) { const d = s8(arg()); PC = (PC + d) & 0xffff; return t; }
        { const d = s8(arg()); if (cond(y - 4)) { PC = (PC + d) & 0xffff; return 12; } return 7; }
      case 1:
        if (y & 1) { v16 = p === 0 ? BC() : p === 1 ? DE() : p === 2 ? hl : SP; setHL(add16(hl, v16)); return t; }
        v16 = arg16(); if (p === 0) sBC(v16); else if (p === 1) sDE(v16); else if (p === 2) setHL(v16); else SP = v16; return t;
      case 2:
        switch (y) {
          case 0: wb(BC(), R8[7]); break; case 1: R8[7] = rb(BC()); break; case 2: wb(DE(), R8[7]); break; case 3: R8[7] = rb(DE()); break;
          case 4: w16(arg16(), hl); break; case 5: setHL(r16(arg16())); break; case 6: wb(arg16(), R8[7]); break; default: R8[7] = rb(arg16());
        }
        return t;
      case 3:
        v16 = (y & 1) ? -1 : 1;
        if (p === 0) sBC((BC() + v16) & 0xffff); else if (p === 1) sDE((DE() + v16) & 0xffff); else if (p === 2) setHL(hl + v16); else SP = (SP + v16) & 0xffff; return t;
      case 4: if (y === 6) { a = EA(); wb(a, inc8(rb(a))); return t + (mode ? 8 : 0); } v = inc8(get8x(y)); set8x(y, v); return t;
      case 5: if (y === 6) { a = EA(); wb(a, dec8(rb(a))); return t + (mode ? 8 : 0); } v = dec8(get8x(y)); set8x(y, v); return t;
      case 6: if (y === 6) { a = EA(); wb(a, arg()); return t + (mode ? 5 : 0); } v = arg(); set8x(y, v); return t;
      default: {
        let A = R8[7], F = R8[6];
        switch (y) {
          case 0: A = ((A << 1) | (A >> 7)) & 0xff; F = (F & (FS | FZ | FP)) | (A & 0x29); break;
          case 1: F = (F & (FS | FZ | FP)) | (A & 1); A = ((A >> 1) | (A << 7)) & 0xff; F |= A & 0x28; break;
          case 2: v = A >> 7; A = ((A << 1) | (F & FC)) & 0xff; F = (F & (FS | FZ | FP)) | v | (A & 0x28); break;
          case 3: v = A & 1; A = ((A >> 1) | ((F & FC) << 7)) & 0xff; F = (F & (FS | FZ | FP)) | v | (A & 0x28); break;
          case 4: {
            const c = F & FC, n = F & FN, lo = A & 15; let h = F & FH, add = 0, nc = c;
            if (h || lo > 9) add = 6; if (c || A > 0x99) { add |= 0x60; nc = 1; }
            if (n) { h = (h && lo < 6) ? FH : 0; A = (A - add) & 0xff; } else { h = lo > 9 ? FH : 0; A = (A + add) & 0xff; }
            F = szp[A] | nc | n | h; break; }
          case 5: A = ~A & 0xff; F = (F & (FS | FZ | FP | FC)) | FH | FN | (A & 0x28); break;
          case 6: F = (F & (FS | FZ | FP)) | FC | (A & 0x28); break;
          default: F = (F & (FS | FZ | FP)) | ((F & FC) ? FH : FC) | (A & 0x28);
        }
        R8[7] = A; R8[6] = F; return t; }
    }
    switch (z) {                            /* x==3 */
      case 0: if (cond(y)) { PC = pop(); return 11; } return 5;
      case 1:
        if (!(y & 1)) { v16 = pop(); if (p === 0) sBC(v16); else if (p === 1) sDE(v16); else if (p === 2) setHL(v16); else { R8[7] = v16 >> 8; R8[6] = v16; } return t; }
        if (p === 0) { PC = pop(); return t; }
        if (p === 1) { for (let i = 0; i < 6; i++) { const s = R8[i]; R8[i] = alt[i]; alt[i] = s; } return t; }
        if (p === 2) { PC = hl; return t; }
        SP = hl; return t;
      case 2: a = arg16(); if (cond(y)) PC = a; return t;
      case 3:
        switch (y) {
          case 0: PC = arg16(); return t;
          case 1: if (mode) { a = (xy() + s8(arg())) & 0xffff; return cb(mode, a); } return cb(0, 0);
          case 2: arg(); portOut(); return t;
          case 3: arg(); R8[7] = portIn(); return t;
          case 4: v16 = r16(SP); w16(SP, hl); setHL(v16); return t;
          case 5: { const d = DE(); sDE(HL()); sHL(d); return t; }
          case 6: iff1 = iff2 = 0; return t;
          default: iff1 = iff2 = 1; eiWait = 1; return t;
        }
      case 4: a = arg16(); if (cond(y)) { push(PC); PC = a; return 17; } return 10;
      case 5:
        if (!(y & 1)) { push(p === 0 ? BC() : p === 1 ? DE() : p === 2 ? hl : (R8[7] << 8) | R8[6]); return t; }
        if (p === 0) { a = arg16(); push(PC); PC = a; return t; }
        if (p === 2) return ed() + extra;
        return t;
      case 6: alu(y, arg()); return t;
      default: push(PC); PC = y * 8; return t;
    }
  }

  /* ---------------------------------------------------------------- driving it */
  let nextIrq = 480000, released = false, releaseAt = 60000000;
  ram1[15] = 0xff;
  function run(seconds) {
    const until = now + Math.floor(seconds * 120000000.0);
    while (now < until) {
      if (now >= nextIrq) { irqLine = 1; nextIrq += 480000; }      /* 250 Hz, held until taken */
      if (!released && now >= releaseAt) { released = true; ram1.fill(0xff); ram1[0xffd] = 0x88; }   /* the 68000, once it has started */
      now += step() * 15;
    }
    qRun();
  }
  function send(code, b) {
    const at = [3, 4, 6, 7, 8, 9, 10, 11, 12];
    ram1[0] = code >> 8; ram1[1] = code & 0xff; for (let i = 0; i < 9; i++) ram1[at[i]] = b ? b[i] : 0; ram1[15] = 0;
  }
  function take() {
    const total = chunks.length * (1 << 16) + filled, out = new Int16Array(total);
    let at = 0;
    for (const c of chunks) { out.set(c, at); at += c.length; }
    out.set(chunk.subarray(0, filled), at); chunks = []; filled = 0;
    return out;
  }
  return { run, send, take, record: (on) => { recording = on; }, traceOn: () => { trace = []; return trace; }, writes: () => writes, taken: () => ram1[15] !== 0, pc: () => PC };
}
if (typeof module !== 'undefined') module.exports = { soundBoard };
