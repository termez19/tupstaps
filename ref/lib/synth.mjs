// Sources for the golden stages: the prototype demos and two synthetic signals with known event positions.
// Everything is deterministic: random numbers come from T.rng with fixed seeds. Signals are Float32Array (like the engine).

export const SOURCE_NAMES = ['kitchen', 'junk drawer', 'impulses', 'tempo100'];
export const slug = (name) => name.replace(/\s+/g, '-');
// file name of a source signal; the sources stage and the analysis stage both write it (same bytes)
export const signalName = (name, sr) => 'src.' + slug(name) + '.' + sr + '.f32';

// impulses: 4 s of a quiet noise floor and 12 events at known samples: clicks (1-3 sample pulses) and decaying sines.
function impulses(T, sr) {
  const r = T.rng(101), rn = T.rng(102), N = Math.round(4 * sr), x = new Float32Array(N), truth = [];
  for (let i = 0; i < N; i++) x[i] = 0.0005 * (rn() * 2 - 1);
  for (let k = 0; k < 12; k++) {
    const t = 0.25 + k * 0.29 + r() * 0.04, p = Math.round(t * sr);
    if (k % 3 === 0) {
      const amp = 0.3 + 0.7 * r();
      x[p] += amp; x[p + 1] -= amp * 0.6; x[p + 2] += amp * 0.2;
      truth.push({ sample: p, t: p / sr, type: 'click', amp, freq: null });
    } else {
      const f = 100 * Math.pow(2, r() * 4.3), dk = 0.03 + 0.05 * r(), amp = 0.4 + 0.5 * r(), L = Math.round(0.25 * sr);
      for (let i = 0; i < L && p + i < N; i++) {
        const s = i / sr;
        x[p + i] += amp * Math.sin(2 * Math.PI * f * s) * Math.exp(-s / dk) * Math.min(1, s / 0.0005);
      }
      truth.push({ sample: p, t: p / sr, type: 'sine', amp, freq: f });
    }
  }
  return { x, truth, meta: { durationSec: 4 } };
}

// tempo100: 8 s of hits on a 100 bpm sixteenth grid (0.15 s): kick on steps 0, 6, 10, snare on 4, 12, hat on every even step.
function tempo100(T, sr) {
  const r = T.rng(201), N = Math.round(8 * sr), x = new Float32Array(N), truth = [], step = 0.15;
  for (let i = 0; i < N; i++) x[i] = 0.0005 * (r() * 2 - 1);
  const KICK = [0, 6, 10], SNARE = [4, 12];
  for (let n = 0; n * step + 0.3 < 8; n++) {
    const s16 = n % 16, p = Math.round(n * step * sr);
    const lane = KICK.includes(s16) ? 'tups' : SNARE.includes(s16) ? 'taps' : s16 % 2 === 0 ? 'percs' : null;
    if (!lane) continue;
    const vel = 0.75 + 0.25 * r();
    if (lane === 'tups') {
      let ph = 0; const L = Math.round(0.3 * sr);
      for (let i = 0; i < L && p + i < N; i++) {
        const s = i / sr; ph += 2 * Math.PI * (48 + 90 * Math.exp(-s / 0.025)) / sr;
        x[p + i] += vel * 0.9 * Math.sin(ph) * Math.exp(-s / 0.1);
      }
    } else if (lane === 'taps') {
      const L = Math.round(0.25 * sr);
      for (let i = 0; i < L && p + i < N; i++) {
        const s = i / sr;
        x[p + i] += vel * (0.7 * (r() * 2 - 1) * Math.exp(-s / 0.05) + 0.4 * Math.sin(2 * Math.PI * 190 * s) * Math.exp(-s / 0.03));
      }
    } else {
      const L = Math.round(0.08 * sr); let prev = 0;
      for (let i = 0; i < L && p + i < N; i++) {
        const s = i / sr, w = r() * 2 - 1;
        x[p + i] += vel * 0.5 * (w - prev) * Math.exp(-s / 0.012); prev = w;
      }
    }
    truth.push({ sample: p, t: p / sr, lane, step: s16 });
  }
  let pk = 0;
  for (let i = 0; i < N; i++) pk = Math.max(pk, Math.abs(x[i]));
  for (let i = 0; i < N; i++) x[i] = x[i] / pk * 0.9;
  return { x, truth, meta: { bpm: 100, stepSec: step, durationSec: 8 } };
}

// { name, sr, x: Float32Array, truth: [...], meta }
export function makeSource(T, name, sr) {
  if (name === 'kitchen' || name === 'junk drawer') { const d = T.demoSource(name, sr); return { name, sr, x: d.x, truth: d.truth, meta: { demo: true } }; }
  if (name === 'impulses') return { name, sr, ...impulses(T, sr) };
  if (name === 'tempo100') return { name, sr, ...tempo100(T, sr) };
  throw new Error('unknown source ' + name);
}
