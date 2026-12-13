// bytes: wav24, crc32, zipStore, kitMap, noteName, midiNotes and midiFile (byte exact). See ref/docs/bytes.md.
// Inputs of every case are written: .f32 samples, .bin files, JSON with the pools and the compact pattern.
import { ANALYSIS_SENS, analyzeCached } from '../lib/slicecache.mjs';

const SR = 48000, SENS = ANALYSIS_SENS[1];

// compact pattern, the same as in the pattern stage: hit = [s, t, rep, forced, slice id or null, gain, rev, rat, rate, semis, roll, of, sub]
const hit = (h) => [h.s, h.t, h.rep ? 1 : 0, h.forced ? 1 : 0, h.slice ? h.slice.id : null, h.gain, h.rev ? 1 : 0, h.rat, h.rate, h.semis, h.roll || 0, h.of || 0, h.sub || 0];
const encPattern = (p) => ({ steps: p.steps, sd: p.sd, dur: p.dur, lanes: p.lanes.map((ln) => ({ on: ln.on.map((v) => (v ? 1 : 0)), rep: ln.rep.map((v) => (v ? 1 : 0)), hits: ln.hits.map(hit) })) });
const hex = (u8) => Buffer.from(u8.buffer, u8.byteOffset, u8.byteLength).toString('hex');

export default {
  kind: 'bytes',
  run(ctx) {
    const T = ctx.T;
    const bytes = (u) => (u instanceof Uint8Array ? u : new Uint8Array(u));

    /* ---------------- wav24 ---------------- */
    {
      // 1: special values: exact full scale, clamping outside -1..1, half-way values (JS rounds them up), -0, tiny, the two ends
      const x1 = [0, -0, 1, -1, 0.5, -0.5, 1.5, -2, 1.0000001, -1.0000001, 1e-9, -1e-9, 0.9999999, -0.9999999, 123456, -123456];
      for (let k = -6; k <= 6; k++) x1.push((k + 0.5) / 8388607, (k - 0.25) / 8388607, (k + 0.75) / 8388607);
      for (let i = 0; i < 64; i++) x1.push(Math.round((i / 63 * 2 - 1) * 1e6) / 1e6);   // a ramp -1..1
      // 2: a loud sine with values far outside -1..1 and a quiet tail, 44100
      const x2 = [];
      for (let i = 0; i < 600; i++) x2.push(Math.sin(i * 0.07) * (1 + 0.4 * (i / 600)) * 1.4);
      for (let i = 0; i < 200; i++) x2.push(Math.sin(i * 0.31) * 0.001);
      // 3: noise from the seeded generator, amplitude 1.2, 48000
      const r = T.rng(11), x3 = [];
      for (let i = 0; i < 3000; i++) x3.push((r() * 2 - 1) * 1.2);
      // 4: a single sample
      const x4 = [0.3];
      const sets = [['special', x1, SR], ['sine44100', x2, 44100], ['noise', x3, SR], ['one', x4, SR]];
      for (const [name, arr, sr] of sets) {
        const f = Float32Array.from(arr);
        const wav = bytes(T.wav24(f, sr));
        ctx.addCase({
          id: 'bytes-wav24-' + name, params: { name, sr, samples: f.length },
          files: { input: ctx.writeF32('bytes.wav24.' + name + '.in.f32', f), result: ctx.writeBytes('bytes.wav24.' + name + '.wav.bin', wav) },
        });
      }
    }

    /* ---------------- crc32 ---------------- */
    {
      const enc = new TextEncoder(), r = T.rng(5);
      const noise = new Uint8Array(1000);
      for (let i = 0; i < noise.length; i++) noise[i] = Math.floor(r() * 256);
      const ramp = new Uint8Array(256);
      for (let i = 0; i < 256; i++) ramp[i] = i;
      const inputs = [
        ['empty', new Uint8Array(0)], ['a', enc.encode('a')], ['abc', enc.encode('abc')], ['check', enc.encode('123456789')],
        ['fox', enc.encode('The quick brown fox jumps over the lazy dog')], ['utf8', enc.encode('Tupsä тапс ✓')],
        ['zeros', new Uint8Array(70)], ['ff', new Uint8Array(33).fill(255)], ['ramp', ramp], ['noise', noise],
      ];
      const list = inputs.map(([name, u]) => ({ name, hex: hex(u), crc: T.crc32(u) }));
      ctx.addCase({
        id: 'bytes-crc32', params: { strings: list.length, note: 'crc is an unsigned 32-bit number' },
        files: { input: ctx.writeJson('bytes.crc32.json', { cases: list.map(({ name, hex: h }) => ({ name, hex: h })) }), result: ctx.writeJson('bytes.crc32.result.json', list.map(({ name, crc }) => ({ name, crc }))) },
      });
    }

    /* ---------------- zipStore ---------------- */
    {
      const enc = new TextEncoder(), r = T.rng(9);
      const wavData = bytes(T.wav24(Float32Array.from({ length: 120 }, (_, i) => Math.sin(i * 0.2) * 0.6), SR));
      const note = enc.encode('tupstaps kit\nthree small files, stored as they are\n');
      const mid = new Uint8Array(40);
      for (let i = 0; i < mid.length; i++) mid[i] = Math.floor(r() * 256);
      const sets = {
        three: [{ name: '01 tups kick C1.wav', data: wavData }, { name: 'readme.txt', data: note }, { name: 'drums/loop ä.mid', data: mid }],
        withEmpty: [{ name: 'empty.bin', data: new Uint8Array(0) }, { name: 'a.txt', data: enc.encode('a') }],
      };
      for (const [name, files] of Object.entries(sets)) {
        const zip = T.zipStore(files);   // the default date: 2026-01-01 00:00:00
        const inputs = {};
        files.forEach((f, i) => { inputs['file' + i] = ctx.writeBytes('bytes.zip.' + name + '.' + i + '.bin', f.data); });
        ctx.addCase({
          id: 'bytes-zip-' + name, params: { files: files.map((f) => ({ name: f.name, size: f.data.length })), date: '2026-01-01 00:00:00 (the default)' },
          files: { ...inputs, result: ctx.writeBytes('bytes.zip.' + name + '.zip.bin', zip) },
        });
      }
    }

    /* ---------------- noteName ---------------- */
    {
      const notes = Array.from({ length: 128 }, (_, i) => i);
      ctx.addCase({
        id: 'bytes-notename', params: { notes: '0..127' },
        files: { result: ctx.writeJson('bytes.notename.json', notes.map((n) => ({ note: n, name: T.noteName(n) }))) },
      });
    }

    /* ---------------- the kit and the patterns (real slices of kitchen 48000 at sens 0.55) ---------------- */
    const base = analyzeCached(ctx, 'kitchen', SR, SENS);
    const kitOf = (kitSize, seed) => {
      const sl = base.map((s) => ({ ...s }));
      const kit = T.pickKit(sl, { kitSize }, T.rng(seed));
      return { kit, pools: T.pools(sl, { kit }) };
    };
    const KA = kitOf(8, 1), KB = kitOf(5, 2);
    const ids = (pools) => pools.map((p) => p.map((s) => s.id));
    const fakePools = (counts) => { let n = 100; return counts.map((c) => Array.from({ length: c }, () => ({ id: n++ }))); };
    const kitJson = (kit) => kit.map((k) => ({ slice: k.slice.id, lane: k.lane, idx: k.idx, note: k.note, name: k.name }));

    /* ---------------- kitMap ---------------- */
    {
      const KM = {
        real: ids(KA.pools).map((p) => p.map((id) => ({ id }))), realB: ids(KB.pools).map((p) => p.map((id) => ({ id }))),
        crowded: fakePools([3, 5, 4, 7, 6]), sparse: fakePools([0, 1, 0, 7, 0]), single: fakePools([1, 0, 0, 0, 0]),
      };
      for (const [name, pools] of Object.entries(KM)) for (const mode of ['pads', 'gm']) {
        const kit = T.kitMap(pools, mode);
        ctx.addCase({
          id: 'bytes-kitmap-' + name + '-' + mode, params: { pools: name, mode, pads: kit.length },
          files: { input: ctx.writeJson('bytes.kitmap.' + name + '.' + mode + '.in.json', { mode, pools: pools.map((p) => p.map((s) => s.id)) }), result: ctx.writeJson('bytes.kitmap.' + name + '.' + mode + '.json', kitJson(kit)) },
        });
      }
    }

    /* ---------------- midiNotes and midiFile ---------------- */
    {
      const mkState = (o) => {
        const S = T.defaultState();
        S.style = o.style; S.hat = o.hat; S.skel = o.skel ?? 0; S.rolls = o.rolls; S.bars = o.bars;
        const info = T.styleInfo(o.style);
        S.bpm = o.bpm ?? Math.round((info.bpm[0] + info.bpm[1]) / 2); S.swing = o.swing ?? info.swing;
        S.curves = T.styleCurves(o.style);
        if (o.tape) Object.assign(S.tape, o.tape);
        return S;
      };
      const longName = 'tupstaps ' + 'long name '.repeat(14);
      const cases = [
        { id: 'normal', o: { style: 'boom bap', hat: 'straight 8ths', rolls: 0, bars: 2, skel: 0.34 }, seed: 2, kit: KA, mode: 'pads', ppq: undefined, name: 'tupstaps ё boom bap' },
        { id: 'rolls', o: { style: 'trap', hat: 'triplet run', rolls: 1, bars: 2 }, seed: 7, kit: KA, mode: 'gm', ppq: undefined, name: longName },
        { id: 'tr', o: { style: 'drill', hat: 'uk drill flick', rolls: 0.5, bars: 2, swing: 0.2 }, seed: 2, kit: KA, mode: 'pads', ppq: undefined, name: 'drill tr' },
        { id: 'stutter', o: { style: 'boom bap', hat: 'straight 16ths', rolls: 0, bars: 2, skel: 0.34, tape: { amt: 1, rev: 0.3, rat: 1, pitch: 5, lanes: [true, true, true, true, true] } }, seed: 7, kit: KA, mode: 'gm', ppq: 960, name: 'stutter' },
        { id: 'onebar', o: { style: 'house', hat: 'offbeat open', rolls: 0.5, bars: 1, bpm: 123 }, seed: 2, kit: KB, mode: 'pads', ppq: 96, name: '' },
      ];
      for (const c of cases) {
        const S = mkState(c.o), R = T.randAll(c.seed);
        const pat = T.buildPattern(S, R, c.kit.pools, T.styleTables(S.style));
        const kit = T.kitMap(c.kit.pools, c.mode);
        const m = T.midiNotes(pat, kit, c.ppq);
        const mid = bytes(T.midiFile(m, S.bpm, c.name));
        const rats = pat.lanes.flatMap((ln) => ln.hits.map((h) => h.rat));
        ctx.addCase({
          id: 'bytes-midi-' + c.id,
          params: { style: S.style, hat: S.hat, rolls: S.rolls, bars: S.bars, bpm: S.bpm, seed: c.seed, mode: c.mode, ppq: c.ppq ?? 480, name: c.name, notes: m.notes.length, rat2: rats.filter((v) => v === 2).length, rat3: rats.filter((v) => v === 3).length },
          files: {
            input: ctx.writeJson('bytes.midi.' + c.id + '.in.json', { bpm: S.bpm, name: c.name, ppq: c.ppq ?? null, mode: c.mode, pools: ids(c.kit.pools), kit: kitJson(kit), pattern: encPattern(pat) }),
            notes: ctx.writeJson('bytes.midi.' + c.id + '.notes.json', m),
            result: ctx.writeBytes('bytes.midi.' + c.id + '.mid.bin', mid),
          },
        });
      }
    }
  },
};
