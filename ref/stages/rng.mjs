// rng: mulberry32 (dsp.js:21), 10000 values for each of 5 seeds. See ref/docs/rng.md.
const SEEDS = [1, 6, 23, 0, 4294967295];
const COUNT = 10000;

export default {
  kind: 'rng',
  run(ctx) {
    for (const seed of SEEDS) {
      const r = ctx.T.rng(seed), v = new Float64Array(COUNT);
      for (let i = 0; i < COUNT; i++) v[i] = r();
      ctx.addCase({ id: 'rng-' + seed, params: { seed, count: COUNT }, files: { values: ctx.writeF64('rng.' + seed + '.f64', v) } });
    }
  },
};
