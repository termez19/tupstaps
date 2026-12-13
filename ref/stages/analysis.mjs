// analysis: onsets, slices and features of the sources, plus lowBands / newBands / blockEnv / percentile on their own.
// See ref/docs/analysis.md.
import { writeSignal } from '../lib/srcfiles.mjs';
import { slug } from '../lib/synth.mjs';

const SOURCES = [['kitchen', 48000], ['junk drawer', 48000], ['kitchen', 44100], ['impulses', 48000], ['tempo100', 48000]];
const SENS = [0.3, 0.55, 0.8];
const ENV_SRC = ['kitchen', 48000], ENV_QS = [0, 0.05, 0.2, 0.5, 0.95, 1];

export default {
  kind: 'analysis',
  run(ctx) {
    const T = ctx.T, I = T.__int;
    for (const [name, sr] of SOURCES) {
      const src = ctx.source(name, sr), x = src.x, signal = writeSignal(ctx, name, sr), ms = Math.round(sr / 1000);
      for (const sens of SENS) {
        const tag = slug(name) + '-' + sr + '-s' + sens;
        const onsets = I.detectOnsets(x, sr, sens);
        const slices = T.analyze(x, sr, sens);
        const total = slices.reduce((a, s) => a + s.data.length, 0), data = new Float32Array(total);
        let off = 0;
        const sl = slices.map((s) => {
          data.set(s.data, off);
          const o = { id: s.id, start: s.start, end: s.end, strength: s.strength, pre: s.pre, auto: s.auto, cls: s.cls, off: s.off, fav: s.fav, feat: s.feat, dataOffset: off, dataLength: s.data.length };
          off += s.data.length;
          return o;
        });
        const nf = I.percentile(T.blockEnv(x, 5 * ms), 0.2);
        const base = 'analysis.' + tag;
        ctx.addCase({
          id: 'analysis-' + tag, params: { source: name, sr, sens, length: x.length },
          files: { input: signal, result: ctx.writeJson(base + '.json', { onsets, nf, slices: sl }), data: ctx.writeF32(base + '.data.f32', data) },
        });
        // lowBands / newBands for two slices of the 0.55 run (first and middle), plus newBands at sample 0 (no pre-window)
        if (sens === 0.55) {
          if (slices.length < 2) throw new Error('analysis: ' + tag + ' has fewer than 2 slices');
          const pair = [0, slices.length >> 1], lows = [], news = [];
          for (const id of pair) {
            const s = slices[id];
            lows.push({ slice: id, sr, out: I.lowBands(s.data, sr) });
            const k = onsets.indexOf(s.start), lim = k >= 0 && k + 1 < onsets.length ? onsets[k + 1] - ms : x.length;
            const n = Math.max(20 * ms, Math.min(60 * ms, lim - s.start));
            news.push({ slice: id, s: s.start, n, sr, out: I.newBands(x, s.start, n, sr) });
          }
          news.push({ slice: null, s: 0, n: 20 * ms, sr, out: I.newBands(x, 0, 20 * ms, sr) });
          ctx.addCase({
            id: 'analysis-bands-' + slug(name) + '-' + sr, params: { source: name, sr, sens, slices: pair },
            files: { input: signal, data: base + '.data.f32', slicesFrom: base + '.json', result: ctx.writeJson('analysis.bands.' + slug(name) + '.' + sr + '.json', { lowBands: lows, newBands: news }) },
          });
        }
      }
    }
    // blockEnv (Float32 per block) and percentile of the envelope, an empty array gives -120
    const [en, esr] = ENV_SRC, bs = 5 * Math.round(esr / 1000), ex = ctx.source(en, esr).x;
    const env = T.blockEnv(ex, bs);
    const pct = ENV_QS.map((q) => ({ q, value: I.percentile(env, q) }));
    pct.push({ q: 0.2, value: I.percentile([], 0.2), note: 'empty input' });
    ctx.addCase({
      id: 'analysis-env', params: { source: en, sr: esr, bs, qs: ENV_QS },
      files: { input: writeSignal(ctx, en, esr), env: ctx.writeF32('analysis.env.f32', env), percentile: ctx.writeJson('analysis.percentile.json', { bs, length: env.length, percentile: pct }) },
    });
  },
};
