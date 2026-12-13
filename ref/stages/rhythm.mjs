// rhythm: sourceRhythm (the recording's own bpm, fit and base tables). See ref/docs/rhythm.md.
// Real cases: the slices of every analysis case (same sources and sens as the analysis stage). Synthetic cases: slices made by hand.
import { ANALYSIS_SOURCES, ANALYSIS_SENS, analyzeCached } from '../lib/slicecache.mjs';
import { slug } from '../lib/synth.mjs';

const SR = 48000;
const pick = (s) => ({ id: s.id, start: s.start, strength: s.strength, auto: s.auto, cls: s.cls, off: s.off });

// events on a 16th grid: steps = [[step, auto], ...]; jitter in seconds; strengths from rng
function grooveSlices(T, { bpm, offset = 0, bars = 2, jitter = 0, seed, cls = {}, off = [], lanes = 'basic' }) {
  const r = T.rng(seed), st = 60 / bpm / 4, ev = [];
  for (let b = 0; b < bars; b++) {
    const o = b * 16;
    const kick = [0, 6, 10], snare = [4, 12], hat = [0, 2, 4, 6, 8, 10, 12, 14];
    for (const s of kick) ev.push([o + s, 'tups']);
    for (const s of snare) ev.push([o + s, 'taps']);
    for (const s of hat) ev.push([o + s, 'percs']);
    if (lanes === 'all') { ev.push([o + 3, 'tones'], [o + 11, 'tones'], [o + 7, 'texture'], [o + 15, 'texture']); }
  }
  ev.sort((a, b) => a[0] - b[0]);
  return ev.map(([step, auto], id) => {
    const t = offset + step * st + (r() * 2 - 1) * jitter, start = Math.round(t * SR);
    return { id, start, strength: Math.round((0.1 + 1.2 * r()) * 1e6) / 1e6, auto, cls: cls[id] ?? null, off: off.includes(id) };
  });
}
function randomSlices(T, seed, n, span) {
  const r = T.rng(seed), starts = [];
  for (let i = 0; i < n; i++) starts.push(Math.round(r() * span * SR));
  starts.sort((a, b) => a - b);
  return starts.map((start, id) => ({ id, start, strength: Math.round(r() * 1e6) / 1e6, auto: T.LANES[Math.floor(r() * 5)], cls: null, off: false }));
}

export default {
  kind: 'rhythm',
  run(ctx) {
    const T = ctx.T;
    const add = (id, params, sr, slices) => {
      const input = ctx.writeJson('rhythm.' + id + '.input.json', { sr, slices });
      // sourceRhythm reads only start, strength, auto, cls, off (id for order); the objects are passed as they are written
      const result = T.sourceRhythm(slices.map((s) => ({ ...s })), sr);
      ctx.addCase({ id: 'rhythm-' + id, params: { ...params, sr, slices: slices.length, null: result === null }, files: { input, result: ctx.writeJson('rhythm.' + id + '.json', result) } });
    };
    for (const [name, sr] of ANALYSIS_SOURCES) for (const sens of ANALYSIS_SENS) {
      const tag = slug(name) + '-' + sr + '-s' + sens;
      const slices = analyzeCached(ctx, name, sr, sens).map(pick);
      add(tag, { source: name, sens, analysis: 'analysis-' + tag }, sr, slices);
    }
    // synthetic: fewer than 6 events (null), off slices do not count, a regular groove, a shifted one with jitter, class overrides, random events
    const g = (o) => grooveSlices(T, o);
    add('syn-null5', { synthetic: 'five events' }, SR, g({ bpm: 120, seed: 1, bars: 1 }).slice(0, 5));
    add('syn-null-off', { synthetic: 'eight events, three off' }, SR, g({ bpm: 120, seed: 2, bars: 1 }).slice(0, 8).map((s, i) => ({ ...s, off: i < 3 })));
    add('syn-six', { synthetic: 'exactly six events' }, SR, g({ bpm: 120, seed: 3, bars: 1 }).slice(0, 6));
    add('syn-groove120', { synthetic: 'two bars, 120 bpm' }, SR, g({ bpm: 120, seed: 4 }));
    add('syn-groove120-all', { synthetic: 'two bars, 120 bpm, all five lanes' }, SR, g({ bpm: 120, seed: 5, lanes: 'all' }));
    add('syn-groove90-shift', { synthetic: '90 bpm, offset 0.13 s, jitter 3 ms, four bars' }, SR, g({ bpm: 90, seed: 6, offset: 0.13, jitter: 0.003, bars: 4 }));
    add('syn-groove70', { synthetic: 'groove at 70 bpm (the search also sees the double tempo)' }, SR, g({ bpm: 70, seed: 7, jitter: 0.002 }));
    add('syn-groove160', { synthetic: 'groove at 160 bpm (the search also sees the half tempo)' }, SR, g({ bpm: 160, seed: 8, jitter: 0.002 }));
    add('syn-groove100-early', { synthetic: '100 bpm, first event at the start of the file, jitter 8 ms (steps may be negative)' }, SR, g({ bpm: 100, seed: 9, offset: 0, jitter: 0.008, bars: 3 }));
    add('syn-cls', { synthetic: 'class overrides (cls) and off slices' }, SR, g({ bpm: 110, seed: 10, lanes: 'all', cls: { 0: 'taps', 3: 'percs', 5: 'tups', 9: 'texture' }, off: [1, 2, 20] }));
    for (const seed of [21, 22, 23]) add('syn-random' + seed, { synthetic: '24 random events in 6 s', seed }, SR, randomSlices(T, seed, 24, 6));
    add('syn-sr44100', { synthetic: '110 bpm at 44100', }, 44100, g({ bpm: 110, seed: 11, jitter: 0.002 }).map((s) => ({ ...s, start: Math.round(s.start * 44100 / SR) })));
  },
};
