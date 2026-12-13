// prepare: prepareFile of ref/session.mjs (index.html:1584-1586, 1589): the channels of a dropped file into mono at the
// rate of the page, the first 90 s, linear resample, normalize. Three small cases. See ref/docs/prepare.md.
import { prepareFile } from '../session.mjs';

// a channel of n samples from the generator: noise with a slowly changing level (no Math.sin: inputs are made of rng only)
function channel(T, seed, n, level) {
  const R = T.rng(seed), x = new Float32Array(n);
  let env = 0.5;
  for (let i = 0; i < n; i++) {
    if (i % 64 === 0) env = 0.15 + R() * 0.85;
    x[i] = (R() * 2 - 1) * env * level;
  }
  return x;
}

const CASES = [
  { id: 'prepare-stereo-44100-48000', rate: 44100, sr: 48000, seconds: 1, levels: [0.8, 0.35], seeds: [101, 102] },
  { id: 'prepare-mono-48000-48000', rate: 48000, sr: 48000, seconds: 1, levels: [0.6], seeds: [201] },
  { id: 'prepare-cut-95s-4000', rate: 4000, sr: 4000, seconds: 95, levels: [0.5], seeds: [301] },
];

export default {
  kind: 'prepare',
  run(ctx) {
    const T = ctx.T;
    for (const c of CASES) {
      const n = Math.round(c.rate * c.seconds);
      const ch = c.seeds.map((seed, i) => channel(T, seed, n, c.levels[i]));
      const { x, cut } = prepareFile(T, ch, c.rate, c.sr);
      if (!(x.length > 0)) throw new Error(c.id + ': empty result');
      const files = {};
      ch.forEach((d, i) => { files['ch' + i] = ctx.writeF32(c.id + '.ch' + i + '.f32', d); });
      files.result = ctx.writeF32(c.id + '.result.f32', x);
      files.meta = ctx.writeJson(c.id + '.meta.json', { rate: c.rate, sr: c.sr, channels: ch.length, inLength: n, outLength: x.length, cut });
      ctx.addCase({ id: c.id, params: { rate: c.rate, sr: c.sr, channels: ch.length, inLength: n, outLength: x.length, cut }, files });
    }
  },
};
