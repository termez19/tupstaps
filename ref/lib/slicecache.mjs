// Shared by the rhythm and kit stages: the same analysis cases as ref/stages/analysis.mjs (sources and sens) and a cache of
// T.analyze results, so the slow analysis runs once per case in one generator run. Do not change the returned slices:
// copy them first (pickKit and scoreSlices write fv and score into the slice objects).
export const ANALYSIS_SOURCES = [['kitchen', 48000], ['junk drawer', 48000], ['kitchen', 44100], ['impulses', 48000], ['tempo100', 48000]];
export const ANALYSIS_SENS = [0.3, 0.55, 0.8];

const caches = new WeakMap();   // T -> Map(name@sr@sens -> slices)
export function analyzeCached(ctx, name, sr, sens) {
  let m = caches.get(ctx.T);
  if (!m) caches.set(ctx.T, m = new Map());
  const key = name + '@' + sr + '@' + sens;
  if (!m.has(key)) m.set(key, ctx.T.analyze(ctx.source(name, sr).x, sr, sens));
  return m.get(key);
}
