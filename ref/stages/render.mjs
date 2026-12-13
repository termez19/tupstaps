// render: renderStems, mix (fast = noRoom and full), laneStems, renderHit and the inner tilt, room and playInto
// on short fixed inputs. Short patterns (1-2 bars, 120 bpm) on the real slices of kitchen. See ref/docs/render.md.
import { ANALYSIS_SENS, analyzeCached } from '../lib/slicecache.mjs';

const SENS = ANALYSIS_SENS[1];   // 0.55
const BPM = 120;

const meta = (s, off) => ({ id: s.id, start: s.start, end: s.end, strength: s.strength, pre: s.pre, auto: s.auto, cls: s.cls, off: s.off, fav: s.fav, feat: s.feat, dataOffset: off, dataLength: s.data.length });
// compact pattern, the same as in the pattern stage: hit = [s, t, rep, forced, slice id or null, gain, rev, rat, rate, semis, roll, of, sub]
const hit = (h) => [h.s, h.t, h.rep ? 1 : 0, h.forced ? 1 : 0, h.slice ? h.slice.id : null, h.gain, h.rev ? 1 : 0, h.rat, h.rate, h.semis, h.roll || 0, h.of || 0, h.sub || 0];
const encPattern = (p) => ({ steps: p.steps, sd: p.sd, dur: p.dur, lanes: p.lanes.map((ln) => ({ on: ln.on.map((v) => (v ? 1 : 0)), rep: ln.rep.map((v) => (v ? 1 : 0)), hits: ln.hits.map(hit) })) });
const concat = (arrs) => { const n = arrs.reduce((a, b) => a + b.length, 0), out = new Float32Array(n); let o = 0; for (const a of arrs) { out.set(a, o); o += a.length; } return out; };

export default {
  kind: 'render',
  run(ctx) {
    const T = ctx.T, I = T.__int;

    // ---- the slices per sample rate (kitchen at sens 0.55), their files and the kit
    const sets = {};
    for (const sr of [48000, 44100]) {
      const base = analyzeCached(ctx, 'kitchen', sr, SENS);
      let total = 0;
      for (const s of base) total += s.data.length;
      const data = new Float32Array(total), list = [];
      let at = 0;
      for (const s of base) { data.set(s.data, at); list.push(meta(s, at)); at += s.data.length; }
      const sl = base.map((s) => ({ ...s }));
      const kit = T.pickKit(sl, { kitSize: 8 }, T.rng(1));
      sets[sr] = {
        base, pools: T.pools(sl, { kit }), kit,
        slicesFile: ctx.writeJson('render.slices.' + sr + '.json', { source: 'kitchen', sr, sens: SENS, slices: list }),
        dataFile: ctx.writeF32('render.slices.' + sr + '.data.f32', data),
      };
    }

    // ---- the state of a case
    const mkState = (o) => {
      const S = T.defaultState();
      const info = T.styleInfo(o.style);
      S.style = o.style; S.hat = o.hat; S.skel = o.skel ?? 0; S.rolls = o.rolls ?? 0; S.bars = o.bars; S.bpm = BPM;
      S.swing = o.swing ?? info.swing; S.curves = T.styleCurves(o.style);
      S.lanes[3].busy = 3; S.lanes[4].busy = 3;   // so that the tones and texture lanes have hits too (texture has no room limit)
      if (o.tape) Object.assign(S.tape, o.tape);
      if (o.snd) o.snd.forEach((v, l) => { if (v) Object.assign(S.snd[l], v); });
      if (o.dirt) S.dirt = { ...o.dirt };
      if (o.lanes) o.lanes.forEach((v, l) => { if (v) Object.assign(S.lanes[l], v); });
      return S;
    };
    const allSnd = (v) => [v, v, v, v, v];
    const ALLTAPE = [true, true, true, true, true];
    const CASES = [
      { id: 'neutral-boombap', style: 'boom bap', hat: 'straight 8ths', bars: 2, seed: 2, sr: 48000, skel: 0.34 },
      { id: 'neutral-trap-44100', style: 'trap', hat: 'triplet flick', bars: 1, seed: 7, sr: 44100, rolls: 0.5 },
      { id: 'neutral-drill', style: 'drill', hat: 'uk drill flick', bars: 1, seed: 2, sr: 48000, rolls: 0.5 },
      { id: 'snd-pitch', style: 'boom bap', hat: 'straight 16ths', bars: 1, seed: 7, sr: 48000, skel: 0.34, snd: [{ pitch: 5 }, { pitch: -7 }, { pitch: 5 }, { pitch: -7 }, { pitch: 5 }] },
      { id: 'snd-decay', style: 'boom bap', hat: 'straight 16ths', bars: 1, seed: 7, sr: 48000, skel: 0.34, snd: allSnd({ decay: 0.4 }) },
      { id: 'snd-tone-up', style: 'boom bap', hat: 'straight 16ths', bars: 1, seed: 7, sr: 48000, skel: 0.34, snd: allSnd({ tone: 0.8 }) },
      { id: 'snd-tone-down', style: 'boom bap', hat: 'straight 16ths', bars: 1, seed: 7, sr: 48000, skel: 0.34, snd: allSnd({ tone: -0.8 }) },
      { id: 'snd-space', style: 'boom bap', hat: 'straight 16ths', bars: 1, seed: 2, sr: 48000, skel: 0.34, snd: [{ space: 0.6 }, { space: 0.6 }, { space: 0.6 }, null, null] },
      { id: 'tape', style: 'trap', hat: 'straight 16ths', bars: 1, seed: 2, sr: 48000, rolls: 0.5, tape: { amt: 1, rev: 0.5, rat: 0.6, pitch: 7, lanes: ALLTAPE } },
      { id: 'dirt-soft', style: 'boom bap', hat: 'straight 8ths', bars: 1, seed: 2, sr: 48000, skel: 0.34, dirt: { amt: 0.7, ch: 'soft' } },
      { id: 'dirt-hard', style: 'boom bap', hat: 'straight 8ths', bars: 1, seed: 2, sr: 48000, skel: 0.34, dirt: { amt: 0.7, ch: 'hard' } },
      { id: 'dirt-fold', style: 'boom bap', hat: 'straight 8ths', bars: 1, seed: 2, sr: 48000, skel: 0.34, dirt: { amt: 0.7, ch: 'fold' } },
      { id: 'mute', style: 'boom bap', hat: 'straight 8ths', bars: 1, seed: 7, sr: 48000, skel: 0.34, lanes: [null, { mute: true }, { mute: true }, null, null], snd: [null, null, { space: 0.4 }, null, null] },
      { id: 'db', style: 'boom bap', hat: 'straight 8ths', bars: 1, seed: 7, sr: 48000, skel: 0.34, lanes: [{ db: 6 }, { db: 6 }, { db: -12 }, { db: 6 }, null] },
    ];

    for (const c of CASES) {
      const set = sets[c.sr], S = mkState(c), R = T.randAll(c.seed);
      const pat = T.buildPattern(S, R, set.pools, T.styleTables(S.style));
      const stems = T.renderStems(pat, c.sr, S);
      const fast = T.mix(stems, S, c.sr, true), full = T.mix(stems, S, c.sr, false);
      const ls = T.laneStems(stems, S, c.sr);
      const base = 'render.' + c.id;
      const result = { sr: c.sr, N: stems[0].length, peak: full.peak, peakFast: fast.peak, laneGain: ls.gain };
      ctx.addCase({
        id: 'render-' + c.id,
        params: { style: c.style, hat: c.hat, bars: c.bars, seed: c.seed, sr: c.sr, bpm: BPM, hits: pat.lanes.map((ln) => ln.hits.length), note: 'stems and laneStems: 5 lanes one after another, N samples each' },
        files: {
          input: ctx.writeJson(base + '.in.json', { sr: c.sr, S, pools: set.pools.map((p) => p.map((s) => s.id)), pattern: encPattern(pat) }),
          slicesFrom: set.slicesFile, data: set.dataFile,
          stems: ctx.writeF32(base + '.stems.f32', concat(stems)),
          mixFast: ctx.writeF32(base + '.mixfast.f32', fast.out),
          mix: ctx.writeF32(base + '.mix.f32', full.out),
          laneStems: ctx.writeF32(base + '.lanestems.f32', concat(ls.stems)),
          result: ctx.writeJson(base + '.json', result),
        },
      });
    }

    // ---- renderHit: three slices (kick, snare, hat of the kit) with different sounds, and one with no sound given
    {
      const set = sets[48000];
      const lanePick = [[0, 0, { pitch: -5, decay: 0.6, tone: -0.5, space: 0 }], [1, 0, { pitch: 3, decay: 1, tone: 0.8, space: 0.2 }], [2, 0, { pitch: 7, decay: 0.3, tone: 0, space: 0 }], [0, 1, null]];
      lanePick.forEach(([lane, j, sn], i) => {
        const sl = set.pools[lane][j];
        if (!sl) throw new Error('render: lane ' + lane + ' has no slice ' + j);
        const out = T.renderHit(sl, sn || undefined, 48000);
        const base = 'render.hit' + (i + 1);
        ctx.addCase({
          id: 'render-hit' + (i + 1), params: { lane, slice: sl.id, sound: sn, sr: 48000, length: out.length },
          files: { input: ctx.writeJson(base + '.in.json', { sr: 48000, slice: sl.id, lane, snd: sn }), slicesFrom: set.slicesFile, data: set.dataFile, result: ctx.writeF32(base + '.f32', out) },
        });
      });
    }

    // ---- tilt: noise and a decaying tone, tone below and above 0, both rates
    {
      const r = T.rng(31);
      const mkSig = (n, sr) => { const x = new Float32Array(n); for (let i = 0; i < n; i++) x[i] = (r() * 2 - 1) * 0.4 + Math.sin(i * 2 * Math.PI * 330 / sr) * Math.exp(-i / (n / 3)) * 0.5; return x; };
      for (const [t, sr, n] of [[0.8, 48000, 4000], [-0.8, 48000, 4000], [-0.3, 44100, 3000], [0.2, 44100, 3000]]) {
        const x = mkSig(n, sr), y = Float32Array.from(x);
        I.tilt(y, t, sr);
        const id = 'tilt-' + (t < 0 ? 'm' : 'p') + Math.abs(t) + '-' + sr, base = 'render.' + id;
        ctx.addCase({ id: 'render-' + id, params: { t, sr, length: n }, files: { input: ctx.writeF32(base + '.in.f32', x), result: ctx.writeF32(base + '.f32', y) } });
      }
    }

    // ---- room: an impulse train and noise; N under and over the 1.6 s warm-up; 48000 and 44100
    {
      const r = T.rng(32);
      const mkSig = (n) => { const x = new Float32Array(n); for (let i = 0; i < n; i++) x[i] = (i % 1500 === 0 ? 0.9 : 0) + (r() * 2 - 1) * 0.05; return x; };
      for (const [sr, n] of [[48000, 6000], [44100, 3000], [48000, 90000]]) {
        const x = mkSig(n), y = T.__int.room(x, sr);
        const id = 'room-' + sr + '-' + n, base = 'render.' + id;
        ctx.addCase({ id: 'render-' + id, params: { sr, length: n, warmup: Math.min(n, Math.round(1.6 * sr)) }, files: { input: ctx.writeF32(base + '.in.f32', x), result: ctx.writeF32(base + '.f32', y) } });
      }
    }

    // ---- playInto: calls one after another into the same Float32 ring of 700 samples; the ring after every call is written
    {
      const r = T.rng(33), N = 700, data = new Float32Array(400);
      for (let i = 0; i < data.length; i++) data[i] = (r() * 2 - 1) * 0.8;
      const calls = [
        { rate: 1, start: 0, maxLen: 1e9, g: 1, fade: 240 },
        { rate: 0.5, start: 100, maxLen: 1e9, g: 0.7, fade: 240 },
        { rate: 1.7, start: 600, maxLen: 1e9, g: 1, fade: 240 },          // wraps over the end of the ring
        { rate: 1, start: -50, maxLen: 300, g: 0.5, fade: 240 },          // negative start wraps
        { rate: 1, start: 2000, maxLen: 1e9, g: 0.3, fade: 240 },         // start beyond the ring
        { rate: 1.3348398541700344, start: 350, maxLen: 30, g: 1, fade: 10 },
        { rate: 2, start: 10, maxLen: 1e9, g: -0.5, fade: null },         // fade not given: 240
        { rate: 1, start: 5, maxLen: 8, g: 1, fade: 240 },                // very short: fade is half of the length at most
        { rate: 0.7490, start: 123, maxLen: 1e9, g: 1, fade: 1 },
        { rate: 3.9, start: 650, maxLen: 1e9, g: 1, fade: 240 },
        { rate: 1, start: 0, maxLen: 0, g: 1, fade: 240 },                // nothing played
        { rate: 1, start: 699, maxLen: 1e9, g: 0.2, fade: 400 },
      ];
      const out = new Float32Array(N), snaps = [];
      for (const c of calls) {
        I.playInto(out, data, c.rate, c.start, c.maxLen, c.g, c.fade === null ? undefined : c.fade);
        snaps.push(Float32Array.from(out));
      }
      ctx.addCase({
        id: 'render-playinto', params: { ring: N, calls: calls.length, note: 'result = the ring after each call, one after another' },
        files: {
          input: ctx.writeJson('render.playinto.in.json', { ring: N, calls }), data: ctx.writeF32('render.playinto.data.f32', data),
          result: ctx.writeF32('render.playinto.f32', concat(snaps)),
        },
      });
    }
  },
};
