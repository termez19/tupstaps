// TupsTaps prototype engine. Pure functions, no DOM and no Web Audio, so node can run it too.
// slicing (spectral flux onsets) -> classes (tups, taps, percs, tones, texture) -> groove (drawn curves + seeded
// random arrays) -> render (stems, mix, dirt). The same state always gives the same sound.
(function (G) {
'use strict';

const LANES = ['tups', 'taps', 'percs', 'tones', 'texture'];
const HUE = { tups: '#ff0000', taps: '#ff9000', percs: '#ffe600', tones: '#00e1ff', texture: '#9a4dff' };
const BLURB = {
  tups: 'low thumps: kicks, knocks on wood, a door',
  taps: 'mid hits: claps, snares, slaps, a dropped spoon',
  percs: 'short bright clicks: hats, keys, a pen on a glass',
  tones: 'hits with a pitch: a mug ping, a bottle, a string',
  texture: 'noise and air: a swish, paper, a breath',
};
// the plain drum word for each lane, shown small under its name
const HINT = { tups: 'kick', taps: 'snare / clap', percs: 'hat / perc', tones: 'tonal', texture: 'noise / fx' };

const clamp01 = v => v < 0 ? 0 : v > 1 ? 1 : v;

function rng(seed) {
  let a = seed >>> 0;
  return function () {
    a = (a + 0x6D2B79F5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

// ---------- FFT ----------
function fft(re, im) {
  const n = re.length;
  for (let i = 1, j = 0; i < n; i++) {
    let bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { let t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
  }
  for (let len = 2; len <= n; len <<= 1) {
    const ang = -2 * Math.PI / len, wr = Math.cos(ang), wi = Math.sin(ang), h = len >> 1;
    for (let i = 0; i < n; i += len) {
      let cr = 1, ci = 0;
      for (let k = 0; k < h; k++) {
        const a = i + k, b = a + h;
        const tr = re[b] * cr - im[b] * ci, ti = re[b] * ci + im[b] * cr;
        re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
        const nc = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = nc;
      }
    }
  }
}
const hannCache = {};
function hann(n) {
  if (hannCache[n]) return hannCache[n];
  const w = new Float64Array(n);
  for (let i = 0; i < n; i++) w[i] = 0.5 - 0.5 * Math.cos(2 * Math.PI * i / (n - 1));
  return (hannCache[n] = w);
}

// ---------- onsets ----------
function detectOnsets(x, sr, sens) {
  const N = 1024, H = 256, nb = N >> 1, win = hann(N);
  const frames = Math.max(0, Math.floor((x.length - N) / H) + 1);
  const flux = new Float64Array(frames);
  let prev = new Float64Array(nb), cur = new Float64Array(nb);
  const re = new Float64Array(N), im = new Float64Array(N);
  for (let f = 0; f < frames; f++) {
    const o = f * H;
    for (let i = 0; i < N; i++) { re[i] = x[o + i] * win[i]; im[i] = 0; }
    fft(re, im);
    let s = 0;
    for (let k = 1; k < nb; k++) {
      cur[k] = Math.log1p(10 * Math.hypot(re[k], im[k]));
      const d = cur[k] - prev[k];
      if (d > 0) s += d;
    }
    flux[f] = f ? s : 0;
    const t = prev; prev = cur; cur = t;
  }
  let mx = 0;
  for (let f = 0; f < frames; f++) mx = Math.max(mx, flux[f]);
  if (mx <= 0) return [];
  for (let f = 0; f < frames; f++) flux[f] /= mx;

  const delta = 0.035 + (1 - sens) * 0.22, W = 8, minGap = Math.round(0.045 * sr);
  const bs = Math.max(1, Math.round(sr / 2000));
  const env = blockEnv(x, bs);   // 0.5 ms blocks
  const cand = [];
  const buf = [];
  for (let f = 1; f < frames - 1; f++) {
    const v = flux[f];
    let isMax = true;
    for (let k = -3; k <= 3 && isMax; k++) if (k && f + k >= 0 && f + k < frames && flux[f + k] > v) isMax = false;
    if (!isMax || v < 0.03) continue;
    buf.length = 0;
    for (let k = Math.max(0, f - W); k <= Math.min(frames - 1, f + W); k++) buf.push(flux[k]);
    buf.sort((a, b) => a - b);
    if (v < buf[buf.length >> 1] + delta) continue;
    cand.push([Math.max(0, f * H - H), f * H + N]);
  }
  // a second detector: a jump in loudness (catches soft, narrow sounds the flux misses: a mug ping, a swish)
  const eb = Math.round(sr / 400), win2 = 8, ne = Math.floor(x.length / eb), db = new Float64Array(ne);   // 20 ms RMS, 2.5 ms hop
  for (let b = 0; b < ne; b++) {
    let q = 0;
    const i0 = Math.max(0, (b - win2 + 1) * eb), i1 = (b + 1) * eb;
    for (let i = i0; i < i1; i++) q += x[i] * x[i];
    db[b] = 10 * Math.log10(q / (i1 - i0) + 1e-12);
  }
  const floor = percentile(db, 0.2), thr = 6 + (1 - sens) * 10;
  for (let b = 16; b < ne; b++) {
    let lo = Infinity, hi = -Infinity;
    for (let k = b - 16; k < b - 8; k++) { lo = Math.min(lo, db[k]); hi = Math.max(hi, db[k]); }
    if (db[b] - lo > thr && db[b] - hi > thr * 0.6 && db[b] > floor + 15) {
      cand.push([Math.max(0, (b - 12) * eb), (b + 2) * eb]);
      b += 16;
    }
  }
  // refine each candidate to the rise of the envelope, then keep one onset per 45 ms
  const ons = cand.map(([a, z]) => {
    const b0 = Math.floor(a / bs), b1 = Math.min(env.length - 1, Math.ceil(z / bs));
    let pk = b0;
    for (let b = b0; b <= b1; b++) if (env[b] > env[pk]) pk = b;
    let b = pk;
    while (b > b0 && env[b - 1] > 0.12 * env[pk] && env[b - 1] <= env[b] * 1.02) b--;
    return Math.max(0, b * bs - Math.round(0.001 * sr));
  }).sort((a, b) => a - b);
  const out = [];
  for (const s of ons) if (!out.length || s - out[out.length - 1] >= minGap) out.push(s);
  return out;
}

function percentile(a, q) {
  const c = Array.from(a).sort((u, v) => u - v);
  return c[Math.min(c.length - 1, Math.floor(q * c.length))] ?? -120;
}

function blockEnv(x, bs) {
  const n = Math.ceil(x.length / bs), e = new Float32Array(n);
  for (let b = 0; b < n; b++) {
    let m = 0;
    for (let i = b * bs, j = Math.min(x.length, i + bs); i < j; i++) { const a = Math.abs(x[i]); if (a > m) m = a; }
    e[b] = m;
  }
  return e;
}

// ---------- slices and classes ----------
// How much low end a hit has, as an amplitude 0..1: the energy below a cutoff in its first 120 ms (the attack kept, the
// tail faded out) against a full-scale 60 ms low sine. One value per cutoff of LOWF (half octaves around 160 Hz), so a
// pitched hit can be read at 160 Hz / rate. Slices share one peak level, so the values compare between hits.
const LOWF = Array.from({ length: 9 }, (_, i) => 40 * Math.pow(2, i / 2));   // 40, 57, 80, 113, 160 ... 640 Hz
function lowBands(d, sr) {
  const N = 8192, n = Math.min(d.length, N, Math.round(0.12 * sr));
  const re = new Float64Array(N), im = new Float64Array(N);
  for (let i = 0; i < n; i++) re[i] = d[i] * (i < n / 2 ? 1 : 0.5 + 0.5 * Math.cos(Math.PI * (2 * i / n - 1)));
  fft(re, im);
  const ref = 0.85 * 0.85 / 2 * 0.06 * sr * N / 2, out = [];   // Parseval: energy = 2 / N * the sum over the bins
  let acc = 0, k = Math.max(1, Math.ceil(25 * N / sr));         // below 25 Hz is rumble, not a thump
  for (const fc of LOWF) {
    for (; k < N / 2 && k * sr / N < fc; k++) acc += re[k] * re[k] + im[k] * im[k];
    out.push(Math.sqrt(Math.min(1, acc / ref)));
  }
  return out;
}
function lowAt(sl, fc) {
  const b = sl && sl.feat && sl.feat.low;
  if (!b) return 0;
  const p = Math.max(0, Math.min(LOWF.length - 1, 2 * Math.log2(fc / LOWF[0]))), i = Math.min(LOWF.length - 2, Math.floor(p));
  return b[i] + (b[i + 1] - b[i]) * (p - i);
}

// The energy in each band of n samples of x from o (outside x counts as silence). BAND = the upper edges, so the bands
// are: sub (under 140 Hz, a kick), low body (140-220, a snare's or a tom's drum), mid (220-2500), high (2500-5000),
// air (over 5000). The window keeps the start of a hit: a 1 ms rise, flat to the middle, a cosine fall. rev mirrors
// it, for the stretch just before an onset.
const BAND = [140, 220, 2500, 5000], LOWB = 2, GROW = 1.5;
function bandEnergy(x, o, n, sr, rev) {
  const N = 4096, re = new Float64Array(N), im = new Float64Array(N);
  n = Math.min(n, N);
  const up = Math.max(1, Math.round(0.001 * sr)), h = n >> 1;
  for (let i = 0; i < n; i++) {
    const j = rev ? n - 1 - i : i;
    re[i] = (x[o + i] || 0) * (j < up ? 0.5 - 0.5 * Math.cos(Math.PI * j / up) : j < h ? 1 : 0.5 + 0.5 * Math.cos(Math.PI * (j - h) / (n - h)));
  }
  fft(re, im);
  const b = new Float64Array(BAND.length + 1);
  for (let k = Math.max(1, Math.ceil(30 * N / sr)), i = 0; k < N / 2; k++) {
    const f = k * sr / N;
    while (i < BAND.length && f >= BAND[i]) i++;
    b[i] += re[k] * re[k] + im[k] * im[k];
  }
  return b;
}
// What is new at an onset: the band energy of the n samples from s minus the same window just before s. In a beat a
// hat lands on the ringing tail of a kick; the tail is in both windows and drops out, the hat stays. A band counts
// only where it grew to more than GROW times what was there (a tail is never perfectly steady), and the two low
// bands are judged as one (the pitch of a ringing kick glides down and would look like new energy lower).
//   nb      each band's share of the new energy
//   fresh   the new energy as a share of all the energy after the onset (1 = a hit out of silence)
//   lowNew  how much of the low end after the onset is new (0 = it all rang on from the hit before)
// Where almost nothing is new (a false onset inside a tail) nb is the plain shares of what sounds.
function newBands(x, s, n, sr) {
  const post = bandEnergy(x, s, n, sr, false), pre = s > 0 ? bandEnergy(x, s - Math.round(0.002 * sr) - n, n, sr, true) : null;
  const nb = new Array(post.length);
  let all = 0, fresh = 0, lw = 0, lp = 0, ld = 0;
  for (let i = 0; i < post.length; i++) { nb[i] = Math.max(0, post[i] - (pre ? GROW * pre[i] : 0)); all += post[i]; }
  for (let i = 0; i < LOWB; i++) { lw += post[i]; lp += pre ? pre[i] : 0; ld += nb[i]; }
  const ln = Math.max(0, lw - GROW * lp), k = ld > 0 ? ln / ld : 0;
  for (let i = 0; i < LOWB; i++) nb[i] *= k;
  for (let i = 0; i < nb.length; i++) fresh += nb[i];
  const plain = !(fresh > 0.005 * all);
  for (let i = 0; i < nb.length; i++) nb[i] = plain ? (all > 0 ? post[i] / all : 0) : nb[i] / fresh;
  return { nb, fresh: all > 0 ? fresh / all : 0, lowNew: lw > 0 ? ln / lw : 0 };
}

// d = the slice (peak 0.85). nw = what is new at its onset (newBands in the recording); without it the slice alone.
function features(d, sr, nw) {
  const n = Math.min(d.length, 4096), N = 4096, w = hann(n);
  const re = new Float64Array(N), im = new Float64Array(N);
  for (let i = 0; i < n; i++) re[i] = d[i] * w[i];
  fft(re, im);
  const P = new Float64Array(N / 2);
  let tot = 0, low = 0, cen = 0;
  for (let k = 1; k < N / 2; k++) {
    const f = k * sr / N, p = re[k] * re[k] + im[k] * im[k];
    P[k] = p; tot += p; cen += f * p;
    if (f < 160) low += p;
  }
  let acc = 0, roll = N / 2 - 1;
  for (let k = 1; k < N / 2; k++) { acc += P[k]; if (acc > 0.85 * tot) { roll = k; break; } }
  let lg = 0, ar = 0, cnt = 0;
  for (let k = Math.max(1, Math.floor(60 * N / sr)); k <= roll; k++) { lg += Math.log(P[k] + 1e-12); ar += P[k]; cnt++; }
  const lowR = tot > 0 ? low / tot : 0, centroid = tot > 0 ? cen / tot : 0;
  const flat = cnt && ar > 0 ? Math.exp(lg / cnt) / (ar / cnt) : 0;
  // pitch confidence: normalised autocorrelation after the attack
  const off = Math.round(0.006 * sr), L = Math.min(2048, d.length - off - Math.round(sr / 60));
  let conf = 0, f0 = 0;
  if (L > 600) {
    const lo = Math.floor(sr / 1500), hi = Math.ceil(sr / 60);
    let e0 = 0;
    for (let i = 0; i < L; i++) e0 += d[off + i] * d[off + i];
    for (let lag = lo; lag <= hi; lag++) {
      let c = 0, e1 = 0;
      for (let i = 0; i < L; i++) { const b = d[off + i + lag]; c += d[off + i] * b; e1 += b * b; }
      const r = c / Math.sqrt(e0 * e1 + 1e-12);
      if (r > conf) { conf = r; f0 = sr / lag; }
    }
  }
  // the time it takes to fall 20 dB from the peak
  const env = blockEnv(d, Math.round(sr / 1000));
  // (the last 5 ms are left out of the search for the peak: the rise of the next hit can leak into the end)
  let pk = 0;
  for (let i = 0, z = env.length > 30 ? env.length - 5 : env.length; i < z; i++) if (env[i] > env[pk]) pk = i;
  let dec = pk;
  while (dec < env.length && env[dec] > env[pk] * 0.1) dec++;
  // the rise: ms from the start until the level first reaches half of its peak (a clap peaks late but rises at once)
  let rise = 0;
  while (rise < pk && env[rise] < 0.5 * env[pk]) rise++;
  nw = nw || newBands(d, 0, Math.min(d.length, Math.round(0.06 * sr)), sr);
  return { lowR, centroid, flat, conf, f0, attack: pk, rise, decay: dec - pk, dur: d.length / sr * 1000, low: lowBands(d, sr),
    nb: nw.nb, fresh: nw.fresh, lowNew: nw.lowNew };
}

// The lane of a hit, from what is new at its onset (f.nb), in this order:
//   tups     the lows carry it: 40% or more under 220 Hz and under 30% above 2.5 kHz (a hat on top of a kick is still
//            a kick), and the low end is a kick's, not a snare's drum: the sub (under 140) is at least a quarter of
//            the low body, or over the first 120 ms the low end settles under 113 Hz (a kick that starts high)
//   tones    a clear pitch that rings (20 dB down takes 100 ms or more), and the hit is mostly new sound
//   percs    bright: the share above 2.5 kHz plus 0.3 x the share above 5 kHz is 0.65 or more
//   texture  no clear pitch and a slow rise (12 ms or more to half of the peak), or a long tail (over 300 ms to fall
//            20 dB, or over 200 ms and noisy), again only if the hit is mostly new sound
//   taps     the rest: a body in the mids (snare, clap, rim)
function classify(f) {
  const [sub, body, , high, air] = f.nb, hi = high + air;
  const settles = f.low[6] > 0 && (f.low[3] / f.low[6]) ** 2 >= 0.4;
  if (sub + body >= 0.4 && hi < 0.3 && (sub >= 0.25 * body || settles)) return 'tups';
  if (f.conf > 0.85 && f.flat < 0.08 && f.dur > 100 && f.decay >= 100 && f.fresh >= 0.5) return 'tones';
  if (hi + 0.3 * air >= 0.65) return 'percs';
  if (f.conf < 0.7 && (f.rise >= 12 || (f.fresh >= 0.5 && (f.decay > 300 || (f.flat > 0.25 && f.decay > 200))))) return 'texture';
  return 'taps';
}

function analyze(x, sr, sens) {
  const ons = detectOnsets(x, sr, sens);
  const ms = Math.round(sr / 1000);
  const nf = percentile(blockEnv(x, 5 * ms), 0.2);
  const slices = [];
  for (let i = 0; i < ons.length; i++) {
    const s = ons[i];
    let e = Math.min(i + 1 < ons.length ? ons[i + 1] - ms : x.length, s + Math.round(1.6 * sr), x.length);
    if (e - s < 15 * ms) continue;
    const env = blockEnv(x.subarray(s, e), ms);
    let pk = 0;
    for (let b = 0; b < env.length; b++) if (env[b] > pk) pk = env[b];
    if (pk < 0.02) continue;
    let last = env.length - 1;
    while (last > 15 && env[last] < Math.max(pk * 0.01, nf * 2.5)) last--;
    e = Math.min(e, s + (last + 1) * ms);
    const d = new Float32Array(x.subarray(s, e));
    const fi = Math.max(1, Math.round(0.0003 * sr)), fo = Math.min(Math.round(0.004 * sr), d.length >> 2);
    for (let k = 0; k < fi; k++) d[k] *= k / fi;
    for (let k = 0; k < fo; k++) d[d.length - 1 - k] *= k / fo;
    let p = 0;
    for (let k = 0; k < d.length; k++) p = Math.max(p, Math.abs(d[k]));
    const g = 0.85 / p;
    for (let k = 0; k < d.length; k++) d[k] *= g;
    const rev = new Float32Array(d.length);
    for (let k = 0; k < d.length; k++) rev[k] = d[d.length - 1 - k];
    // what is new at the onset is read in the recording: up to 60 ms, never into the next hit
    const lim = i + 1 < ons.length ? ons[i + 1] - ms : x.length;
    const feat = features(d, sr, newBands(x, s, Math.max(20 * ms, Math.min(60 * ms, lim - s)), sr));
    let pre = 0;
    for (let k = Math.max(0, s - 20 * ms); k < s; k++) pre = Math.max(pre, Math.abs(x[k]));
    slices.push({ id: slices.length, start: s, end: e, data: d, rev, feat, auto: classify(feat), cls: null, off: false, fav: false,
      strength: pk, pre: pre / pk });
  }
  return slices;
}
const classOf = sl => sl.cls || sl.auto;

// ---------- groove ----------
// A style is a genre's skeleton with loose parts around it:
//   skel  variants of the kick and snare skeleton, [tups, taps], one picked by S.skel. A string of 16 or 32 steps:
//         x = an anchor, o = a soft anchor (a ghost), . = free. Anchors do not follow the offbeat and repeat curves
//         and give way only where the density is drawn very low (x under 0.25, o under 0.35).
//   base  where the embellishments like to fall in a bar of 16ths: the chance at density 0.5 (a digit / 10)
//   hats  the hat figures (HATS) that fit, one picked by the dice; rolls = how often their rolls fire to start with
// "the source itself" is built from the recording's own rhythm (sourceRhythm) and has no skeleton.
const C = a => a.map(([x, y]) => ({ x, y }));
const W = s => Array.from(s, c => c === '.' ? 0 : c === 'x' ? 1 : +c / 10);
const B = (tups, taps, percs, tones, texture) => ({ tups: W(tups), taps: W(taps), percs: W(percs), tones: W(tones), texture: W(texture) });
const BACK = '....x.......x...', THREE = '........x.......', FOUR = 'x...x...x...x...', DEMBOW = '...x..x....x..x.';
const TRAP_HATS = ['8ths, roll into the snare', '16ths, roll into the snare', 'triplet flick', 'triplet run', 'stutter 1/64',
  'half-bar ramp up', 'ramp down', 'pitch dive', '32nd bursts', 'gaps and fills', 'double time'];
const DRILL_SN = '........x.......' + '............x...';
const DRILL_HATS = ['drill tresillo', 'uk drill flick', 'uk drill gallop', 'uk drill skip', 'ny drill drive', 'ny drill rolls'];
const STYLES = {
  loose: { genre: 'free', bpm: [86, 104], swing: 0.18, base: {
      tups:    [1, 0, .1, .2, .12, 0, .1, .3, .62, 0, .35, .12, .1, 0, .25, .2],
      taps:    [0, 0, .05, 0, 1, 0, .05, .15, 0, .05, .1, 0, 1, 0, .15, .3],
      percs:   [.7, .25, .6, .25, .7, .25, .6, .3, .7, .25, .6, .25, .7, .3, .6, .35],
      tones:   [.3, 0, .15, .35, 0, .2, .4, 0, .25, 0, .3, .4, 0, .35, .1, .2],
      texture: [.55, 0, 0, 0, 0, 0, 0, 0, .3, 0, 0, 0, 0, 0, .1, 0] },
    curves: { density: [[0, .42], [.45, .5], [.84, .58], [.89, .92], [1, .92]], offbeat: [[0, .12], [.5, .32], [1, .2]], repeat: [[0, .6], [1, .6]] } , hats: ['free'], rolls: 0.15 },
  // --- trap: half-time, the clap on 3, sparse 808 kicks over two bars, the hats do the talking
  trap: { genre: 'trap', bpm: [130, 150], swing: 0, skel: [
      ['x......x..x.....' + 'x..x......x..x..', THREE],
      ['x.....x....x..x.' + 'x.....x...x.....', THREE],
      ['x..x..x......x..' + '..x...x...x.....', THREE + '........x......o']],
    base: B('...1..1....1..1.', '..........1.1..2', '................', '3.....2....3..1.', '5...............'),
    curves: { density: [[0, .5], [.85, .55], [.9, .8], [1, .8]], offbeat: [[0, .05], [1, .1]], repeat: [[0, .6], [1, .55]] },
    hats: TRAP_HATS, rolls: 0.5 },
  'trap bounce': { genre: 'trap', bpm: [140, 160], swing: 0, skel: [
      ['x..x..x...x..x..' + 'x..x..x...x.x...', THREE],
      ['x.x...x..x....x.' + 'x.x...x..x..x...', THREE + '........x.....o.'],
      ['x..x...x..x...x.', THREE]],
    base: B('.....1.....1...1', '....1.......2..1', '................', '2..2....2..2....', '4.......2.......'),
    curves: { density: [[0, .55], [.8, .6], [1, .85]], offbeat: [[0, .04], [1, .08]], repeat: [[0, .7], [1, .6]] },
    hats: ['32nd bursts', '16ths, roll into the snare', 'half-bar ramp up', 'double time', 'straight 16ths'], rolls: 0.6 },
  // drill: a two-bar phrase. The snare on beat 3 of the first bar and on beat 4 of the second (step 8, then step 28),
  // few kicks, on the points of the 3+3+2 the hats play or right after the snare; ghost snares only in the last bar
  drill: { genre: 'trap', bpm: [138, 150], swing: 0, skel: [
      ['x..x..x....x..x.' + 'x..x..x...x.....', DRILL_SN],
      ['x.............x.' + 'x..x..x.......x.', DRILL_SN],
      ['x.....x.....x...' + '..x.....x.....o.', DRILL_SN],
      ['x..x..x.......x.' + 'x..x..x...x.....' + 'x..x..x.......x.' + 'x..x..x...x...x.', DRILL_SN + THREE + '.......o..o.x...']],
    base: B('.......1.....1..', '...1...........1', '................', '2.....2...2.....', '4...............'),
    curves: { density: [[0, .5], [.9, .58], [1, .78]], offbeat: [[0, .1], [.5, .2], [1, .1]], repeat: [[0, .55], [1, .5]] },
    hats: DRILL_HATS, rolls: 0.4 },
  // phonk (drift): fast, half-time with the clap on 3, a busy 808, 8th hats with rolls, a cowbell riff on the tones
  phonk: { genre: 'trap', bpm: [130, 160], swing: 0.04, skel: [
      ['x..x......x.....' + 'x..x..x...x..x..', THREE],
      ['x.....x...x.....' + 'x.....x.x..x....', THREE],
      ['x..x..x...x..x..', THREE + '........x.....o.']],
    base: B('......1......1..', '...........1..1.', '................', '6..5..5.4..5..4.', '5.......2.......'),
    curves: { density: [[0, .5], [.85, .56], [.9, .82], [1, .82]], offbeat: [[0, .06], [1, .12]], repeat: [[0, .72], [1, .62]] },
    hats: ['straight 8ths', '16ths, roll into the snare', 'triplet flick', 'memphis 8ths'], rolls: 0.35 },
  // memphis: the Memphis tape sound behind phonk, slow and swung, the kick on 1 and a push or two, the snare on 2 and 4,
  // 8th hats with an open one on an offbeat, the cowbell riff on the tones
  memphis: { genre: 'trap', bpm: [80, 100], swing: 0.2, skel: [
      ['x..x......x.....', BACK],
      ['x......x..x.....' + 'x..x......x..x..', BACK],
      ['x.....x...x..x..', BACK + '....x.......x..o']],
    base: B('......1......1..', '.......1.......1', '................', '6..5..5.4..5..4.', '6.......3.......'),
    curves: { density: [[0, .5], [.85, .55], [.9, .8], [1, .8]], offbeat: [[0, .08], [1, .14]], repeat: [[0, .75], [1, .65]] },
    hats: ['memphis 8ths', 'straight 8ths', '8ths with a skip', 'offbeat open'], rolls: 0.2 },
  // rage: fast, loud and repetitive, a distorted 808 bouncing around the clap on 3, sparse hats, rolls at the phrase end
  rage: { genre: 'trap', bpm: [150, 170], swing: 0.03, skel: [
      ['x.....x.x.......' + 'x.....x.x..x..x.', THREE],
      ['x..x..x...x..x..', THREE],
      ['x.x...x.x...x.x.' + 'x.x...x...x.....', THREE + '........x.....o.']],
    base: B('...1.......1....', '..............1.', '................', '4...3...4...3...', '6.......4.......'),
    curves: { density: [[0, .55], [.85, .6], [1, .85]], offbeat: [[0, .03], [1, .06]], repeat: [[0, .82], [1, .72]] },
    hats: ['sparse, phrase rolls', 'straight 8ths', 'triplet flick', 'half-bar ramp up'], rolls: 0.35 },
  // plugg: airy and sparse, a lazy kick that often drops out, the clap on 3, 8th hats in clusters, hardly any rolls
  plugg: { genre: 'trap', bpm: [130, 150], swing: 0.08, skel: [
      ['x.......x.x.....', THREE],
      ['x......x..x.....' + 'x.......x.....x.', THREE],
      ['x.....x.......x.', THREE + '........x.....o.'],
      ['x...............' + '..........x.....', THREE]],
    base: B('...........1....', '..............1.', '................', '4.....3...3.....', '5...............'),
    curves: { density: [[0, .42], [.85, .48], [1, .66]], offbeat: [[0, .08], [1, .14]], repeat: [[0, .75], [1, .68]] },
    hats: ['straight 8ths', '8ths with a skip', 'offbeat open', 'gaps and fills'], rolls: 0.15 },
  // detroit: the snare back on 2 and 4, short and dry, a jumpy layered kick off the 808, quick hats with rolls and
  // triplet fills
  detroit: { genre: 'trap', bpm: [90, 110], swing: 0.1, skel: [
      ['x..x..x...x..x..', BACK],
      ['x.xx..x..x..x...' + 'x..x.x....x..x.x', BACK],
      ['x..x...xx..x..x.', BACK + '....x..o....x...']],
    base: B('.....1.......1..', '.......1.......2', '.1.1.1.1.1.1.1.2', '3...3..3..3...2.', '4.......2.......'),
    curves: { density: [[0, .5], [.88, .55], [1, .78]], offbeat: [[0, .08], [1, .14]], repeat: [[0, .7], [1, .6]] },
    hats: ['straight 16ths', '16ths, roll into the snare', 'triplet flick', '8ths with a skip', 'gaps and fills'], rolls: 0.35 },

  // --- boom bap: the snare on 2 and 4, the kick on 1 and around the "and" of 3, swung
  'boom bap': { genre: 'boom bap', bpm: [84, 98], swing: 0.32, skel: [
      ['x.........x.....', BACK],
      ['x......o..x....o', BACK],
      ['x.....x...x.....' + 'x.x.......x...o.', BACK],
      ['x.x.......x.....' + 'x.........xx....', BACK]],
    base: B('...1...2......2.', '.......1.1.....2', '.1.1.1.2.1.1.1.3', '3..3..3...2..3..', '5.......2.......'),
    curves: { density: [[0, .48], [.86, .52], [.9, .82], [1, .82]], offbeat: [[0, .08], [1, .14]], repeat: [[0, .72], [1, .62]] },
    hats: ['straight 8ths', '8ths with a skip', 'straight 16ths'], rolls: 0.15 },
  dusty: { genre: 'boom bap', bpm: [70, 86], swing: 0.42, skel: [
      ['x......o..x.....', BACK],
      ['x.........xo....' + 'x.....o...x.....', '....x..o....x...'],
      ['x..o......x.....', '....x.......x..o']],
    base: B('......1......1..', '.........1....1.', '...1...1...1...2', '3....3....3..2..', '6.......3.......'),
    curves: { density: [[0, .45], [1, .5]], offbeat: [[0, .15], [.5, .28], [1, .18]], repeat: [[0, .75], [1, .7]] },
    hats: ['8ths with a skip', 'straight 8ths'], rolls: 0.15 },
  // golden era: the 90s New York sound, a hard kick that pushes the "and" of 2 and 3, a fat snare on 2 and 4,
  // less swing than boom bap (Premier)
  'golden era': { genre: 'boom bap', bpm: [88, 102], swing: 0.24, skel: [
      ['x.....x...x.....' + 'x......o..x..x..', BACK],
      ['x.x.......x..x..', BACK],
      ['x.....x...x.....' + 'x.x.......x.....', BACK + '....x......o.o..']],
    base: B('...1...1......1.', '.......1.1.....1', '.1.1.1.2.1.1.1.3', '3..3..2...3..2..', '5.......2.......'),
    curves: { density: [[0, .5], [.86, .54], [.9, .8], [1, .8]], offbeat: [[0, .08], [1, .14]], repeat: [[0, .75], [1, .65]] },
    hats: ['straight 8ths', '8ths with a skip', 'straight 16ths'], rolls: 0.1 },
  // lo-fi: slow and swung, a soft late kick, ghost snares around the backbeat, a lot of record noise
  'lo-fi': { genre: 'boom bap', bpm: [65, 85], swing: 0.4, skel: [
      ['x.......x.x.....', BACK],
      ['x......o..x.....' + 'x.........x..o..', BACK + '....x..o....x..o'],
      ['x.x.......x.....', '....x.......x.o.']],
    base: B('.......1......1.', '...1...1.......2', '.1.2.1.2.1.2.1.2', '4...3...4...3...', '7...2...5...2...'),
    curves: { density: [[0, .4], [1, .46]], offbeat: [[0, .12], [.5, .24], [1, .16]], repeat: [[0, .8], [1, .74]] },
    hats: ['8ths with a skip', 'straight 8ths'], rolls: 0.1 },
  // jazzy: a light kick under a ride cymbal in triplet swing, rim and ghost snares, chords on the tones
  jazzy: { genre: 'boom bap', bpm: [80, 96], swing: 0.3, skel: [
      ['x.........x.....', BACK],
      ['x......o..x.....' + 'x.x.......x.....', BACK],
      ['x..x......x..o..', '....x..o....x...']],
    base: B('......1......1..', '.......1..1....1', '.1.1.1.1.1.1.1.2', '4..3..3.4...3..2', '4.......2.......'),
    curves: { density: [[0, .46], [.88, .5], [1, .7]], offbeat: [[0, .12], [1, .2]], repeat: [[0, .72], [1, .64]] },
    hats: ['jazz ride', '8ths with a skip', 'straight 8ths'], rolls: 0.15 },

  // --- hip hop
  // west coast: the kick on 1 and 3 with offbeat pushes, the clap on 2 and 4, closed 8ths with open hats on the hits,
  // nearly straight (the looseness is in the hand, not in the swing)
  'west coast': { genre: 'hip hop', bpm: [90, 102], swing: 0.08, skel: [
      ['x..x....x.x.....', BACK],
      ['x.....x.x..x....', BACK],
      ['x..x..x...x.....' + 'x..x....x.x...x.', BACK]],
    base: B('......1......11.', '.......1.......2', '.1.1.1.1.1.1.1.2', '3..3....3.3..2..', '4.......2.......'),
    curves: { density: [[0, .5], [.88, .55], [1, .75]], offbeat: [[0, .06], [1, .1]], repeat: [[0, .75], [1, .65]] },
    hats: ['straight 8ths', 'offbeat open', 'straight 16ths', '8ths with a skip'], rolls: 0.15 },
  modern: { genre: 'hip hop', bpm: [88, 104], swing: 0.06, skel: [
      ['x......x.x......', BACK],
      ['x..x......x.x...', BACK],
      ['x.....x...x.....' + 'x.x.......x..x..', BACK + '....x.......x..o']],
    base: B('...1..1......1..', '.......1..1....2', '................', '3.....3..2...3..', '5...............'),
    curves: { density: [[0, .5], [.87, .55], [.92, .8], [1, .8]], offbeat: [[0, .05], [1, .1]], repeat: [[0, .7], [1, .6]] },
    hats: ['straight 8ths', '8ths, roll into the snare', 'triplet flick', 'straight 16ths', '32nd bursts'], rolls: 0.3 },
  // jersey: the kick in two quarters, two dotted 8ths and an 8th, straight, the snare on 2 and 4 with quick extra hits
  jersey: { genre: 'hip hop', bpm: [130, 140], swing: 0, skel: [
      ['x...x...x..x..x.', BACK],
      ['x...x...x..x..x.' + 'x...x..xx..x..x.', BACK + '....x.......x.o.'],
      ['x...x...x..x..x.', '....x.......x.o.'],
      ['x...x...x..x..x.', '....x...o..ox...' + '....x...o.oox...']],
    base: B('......1.........', '.......22..2...2', '.1.1.1.1.1.1.1.1', '2..2....2..2..2.', '4.......2.......'),
    curves: { density: [[0, .52], [1, .6]], offbeat: [[0, .03], [1, .06]], repeat: [[0, .8], [1, .75]] },
    hats: ['straight 8ths', 'offbeat open', 'triplet flick'], rolls: 0.25 },
  // g-funk: laid back, the kick on 1 and just before 3, the snare on 2 and 4, smooth 16ths, a whining lead on the tones
  'g-funk': { genre: 'hip hop', bpm: [90, 98], swing: 0.12, skel: [
      ['x......x..x.....', BACK],
      ['x.x....x..x.....' + 'x......x..x..x..', BACK],
      ['x..x...x..x.....', BACK + '....x..o....x...']],
    base: B('...1......1...1.', '.......1.......2', '.1.1.1.1.1.1.1.2', '4..3..4.3..3..4.', '3.......2.......'),
    curves: { density: [[0, .5], [.88, .54], [1, .72]], offbeat: [[0, .06], [1, .1]], repeat: [[0, .78], [1, .7]] },
    hats: ['straight 16ths', '8ths with a skip', 'offbeat open'], rolls: 0.1 },
  // crunk: straight and hard, a booming kick, claps on 2 and 4, 8th hats with an open one at the bar end, chants
  crunk: { genre: 'hip hop', bpm: [96, 108], swing: 0, skel: [
      ['x..x....x..x....', BACK],
      ['x..x..x.x..x....' + 'x..x....x..x..x.', BACK],
      ['x.x.............' + 'x.x.....x.x.....', BACK + '....x.......x.o.']],
    base: B('......1.......1.', '..............12', '.1.1.1.1.1.1.1.1', '3...3...3...3...', '5.......3.......'),
    curves: { density: [[0, .52], [.85, .56], [1, .85]], offbeat: [[0, .03], [1, .06]], repeat: [[0, .82], [1, .72]] },
    hats: ['straight 8ths', 'offbeat open', 'straight 16ths'], rolls: 0.2 },
  // bounce: New Orleans, the Triggerman break (an approximation), a skipping kick, extra snares after the backbeat,
  // busy hats
  bounce: { genre: 'hip hop', bpm: [94, 110], swing: 0.08, skel: [
      ['x..x..x...x.....', '....x..o....x...'],
      ['x..x..x.x..x....', BACK],
      ['x.....x.x.....x.' + 'x..x..x...x..x..', BACK + '....x..o.o..x...']],
    base: B('.....1.......1..', '.......2...1...2', '.2.2.2.2.2.2.2.3', '3..3....3..3....', '4.......2.......'),
    curves: { density: [[0, .55], [.88, .6], [1, .82]], offbeat: [[0, .04], [1, .08]], repeat: [[0, .8], [1, .72]] },
    hats: ['straight 16ths', 'offbeat open', 'gaps and fills'], rolls: 0.25 },
  // old school: an early 80s drum machine, straight and steady, the 808 kick, claps on 2 and 4, plain 8th hats
  'old school': { genre: 'hip hop', bpm: [96, 110], swing: 0.05, skel: [
      ['x......xx.......', BACK],
      ['x.....x.x.....x.', BACK],
      ['x......x..x.....' + 'x.....x.x.......', BACK + '....x.......x.oo']],
    base: B('......1.......1.', '..............11', '.1.1.1.1.1.1.1.1', '3.......3.......', '4.......2.......'),
    curves: { density: [[0, .5], [.9, .54], [1, .7]], offbeat: [[0, .02], [1, .04]], repeat: [[0, .88], [1, .8]] },
    hats: ['straight 8ths', 'straight 16ths', 'gaps and fills', 'offbeat open'], rolls: 0.05 },

  // --- edm
  house: { genre: 'edm', bpm: [120, 128], swing: 0.16, skel: [
      [FOUR, BACK],
      [FOUR, BACK + '....x.......x..o']],
    base: B('..............1.', '.......1.......2', '.2.2.2.2.2.2.2.3', '..3..4.3..3..4.2', '4.............3.'),
    curves: { density: [[0, .5], [.5, .55], [1, .65]], offbeat: [[0, .04], [1, .08]], repeat: [[0, .8], [1, .7]] },
    hats: ['offbeat open', 'quarters', 'straight 16ths'], rolls: 0.1 },
  'tech house': { genre: 'edm', bpm: [124, 128], swing: 0.3, skel: [
      [FOUR, BACK],
      [FOUR, '....x..o....x...'],
      [FOUR, '....x..o....x..o']],
    base: B('...............1', '.1.....1.1...1..', '.3.2.3.3.3.2.3.4', '.3..3..3.3..3...', '3.......3.......'),
    curves: { density: [[0, .52], [1, .62]], offbeat: [[0, .05], [1, .1]], repeat: [[0, .82], [1, .75]] },
    hats: ['offbeat open', 'straight 16ths'], rolls: 0.1 },
  'big room': { genre: 'edm', bpm: [126, 132], swing: 0, skel: [
      [FOUR, BACK],
      [FOUR + 'x...x...x...x.o.', BACK],
      [FOUR, BACK + '....x.......xooo']],
    base: B('................', '..............12', '.1.1.1.1.1.1.1.1', '3..3..3.3..3..3.', '5.......3.......'),
    curves: { density: [[0, .5], [.75, .55], [1, .9]], offbeat: [[0, .02], [1, .04]], repeat: [[0, .85], [1, .7]] },
    hats: ['offbeat open', 'straight 16ths', 'straight 8ths'], rolls: 0.1 },
  dubstep: { genre: 'edm', bpm: [138, 142], swing: 0, skel: [
      ['x.........o.....', THREE],
      ['x.....x.........' + 'x..........x....', THREE],
      ['x..x............' + 'x.....x......o..', THREE]],
    base: B('......1...1..1..', '............1..1', '................', '3.....3....3....', '6.......3.......'),
    curves: { density: [[0, .45], [.5, .6], [.75, .45], [1, .75]], offbeat: [[0, .12], [1, .2]], repeat: [[0, .55], [1, .5]] },
    hats: ['dubstep 16ths', 'straight 8ths', 'triplet flick', '16ths, roll into the snare'], rolls: 0.25 },
  'drum & bass': { genre: 'edm', bpm: [170, 178], swing: 0, skel: [
      ['x.........x.....', BACK],
      ['x.........x.....' + 'x......x..x.....', BACK],
      ['x.x.......x.....', '....x..o.o..x...']],
    base: B('.......1.....1..', '.......1.1....12', '.1.2.1.2.1.2.1.2', '3.....3...3...2.', '5.......2.......'),
    curves: { density: [[0, .5], [.9, .55], [1, .8]], offbeat: [[0, .05], [1, .1]], repeat: [[0, .7], [1, .6]] },
    hats: ['straight 16ths', 'straight 8ths', '8ths with a skip'], rolls: 0.15 },

  // --- reggaeton: the kick on every beat, the snare on the dembow (steps 3, 6, 11, 14)
  dembow: { genre: 'reggaeton', bpm: [85, 100], swing: 0, skel: [
      [FOUR, DEMBOW],
      [FOUR, '...x..x..o.x..x.'],
      [FOUR, DEMBOW + '...x..x....x.oxo']],
    base: B('..............1.', '.........1.....2', '.1.1.1.1.1.1.1.1', '3..3..3.3..3..3.', '4.......2.......'),
    curves: { density: [[0, .5], [.9, .55], [1, .7]], offbeat: [[0, .02], [1, .05]], repeat: [[0, .85], [1, .75]] },
    hats: ['dembow shaker', 'quarters', 'straight 8ths', 'straight 16ths'], rolls: 0.15 },
  // perreo: the dembow pushed harder, a tresillo kick now and then, busier 16ths and rolls
  perreo: { genre: 'reggaeton', bpm: [90, 104], swing: 0, skel: [
      [FOUR, DEMBOW],
      ['x..x..x.x..x..x.', DEMBOW],
      [FOUR, DEMBOW + '...x..xo...x..x.']],
    base: B('.......1.......1', '.......3.......3', '.1.1.1.1.1.1.1.1', '3..3..3....3..3.', '5...............'),
    curves: { density: [[0, .52], [1, .62]], offbeat: [[0, .02], [1, .05]], repeat: [[0, .85], [1, .8]] },
    hats: ['straight 16ths', 'dembow shaker', 'straight 8ths'], rolls: 0.2 },
  moombahton: { genre: 'reggaeton', bpm: [100, 110], swing: 0, skel: [
      [FOUR, DEMBOW],
      [FOUR, DEMBOW + '...x..x....x.oxo']],
    base: B('..............1.', '..........1....2', '.1.2.1.2.1.2.1.2', '..3..3....3..3.2', '4.......3.......'),
    curves: { density: [[0, .5], [.75, .55], [1, .8]], offbeat: [[0, .03], [1, .06]], repeat: [[0, .82], [1, .7]] },
    hats: ['offbeat open', 'dembow shaker', 'straight 16ths'], rolls: 0.1 },
  // dembow dominicano: fast and sharp, the kick on every beat, the dembow snare with extra ghost hits, rattling 16ths
  'dembow dominicano': { genre: 'reggaeton', bpm: [115, 130], swing: 0, skel: [
      [FOUR, DEMBOW],
      ['x..x..x.x..x..x.', DEMBOW],
      [FOUR, '...x..x.o..x..x.' + '...x..x....x.oxo']],
    base: B('..............1.', '.....1.1.....1.2', '.2.2.2.2.2.2.2.3', '3..3..3.3..3..3.', '4.......2.......'),
    curves: { density: [[0, .55], [.85, .6], [1, .78]], offbeat: [[0, .02], [1, .05]], repeat: [[0, .85], [1, .75]] },
    hats: ['dembow shaker', 'straight 16ths', '32nd bursts', 'gaps and fills'], rolls: 0.3 },
  // lento: slow and sensual, the dembow on a kick on every beat or a thinned out kick, few hats
  lento: { genre: 'reggaeton', bpm: [80, 92], swing: 0.08, skel: [
      [FOUR, DEMBOW],
      ['x.......x.......', DEMBOW],
      ['x.......x..x....' + FOUR, DEMBOW]],
    base: B('...........1....', '.......1.......1', '.1...1...1...1..', '3..3..3...3..3..', '5.......3.......'),
    curves: { density: [[0, .42], [.9, .48], [1, .6]], offbeat: [[0, .04], [1, .08]], repeat: [[0, .85], [1, .8]] },
    hats: ['straight 8ths', 'quarters', 'offbeat open'], rolls: 0.05 },
  // dancehall: Jamaica. The ragga 3+3+2 (kick 0, 3, 8, 11, the snare on 6 and 14), the dembow snare over a kick on
  // every beat, steppers (a kick on every beat, the snare on 3) or the old one drop (kick and snare together on 3).
  // The variants are picked evenly, so ragga and the dembow are listed twice: steppers and one drop come up less often
  dancehall: { genre: 'reggaeton', bpm: [88, 104], swing: 0.06, skel: [
      ['x..x....x..x....', '......x.......x.'],
      [FOUR, DEMBOW],
      ['x..x....x..x....', '......x.......x.'],
      [FOUR, DEMBOW],
      [FOUR, THREE],
      ['........x.......', THREE]],
    base: B('...1......1.....', '..........1....1', '.1.1.1.1.1.1.1.1', '..3...3...3...3.', '4.......2.......'),
    curves: { density: [[0, .5], [.88, .54], [1, .7]], offbeat: [[0, .08], [1, .14]], repeat: [[0, .82], [1, .74]] },
    hats: ['straight 8ths', 'offbeat open', '8ths with a skip'], rolls: 0.1 },
};
const GENRES = [...new Set(Object.values(STYLES).map(v => v.genre))];

// Hat figures for the percs lane. line = the steady part on the 16th grid, 16, 32 or 64 steps: x accent, a a bit
// softer, o soft, g a ghost, . nothing (ACC).
// grid = parts of the line that run on another grid, always there like the line itself (they are not rolls and do
// not listen to S.rolls): tr(at, len, pat, pit) = from step at of the line, over len 16ths, pat.length notes spread
// evenly, each character one note or a rest, in the line's letters; pit = semitones from the first note to the last.
// len 2 and 3 letters = 1/16 triplets · len 4 and 3 letters = 1/8 triplets · len 2 and 4 letters = 1/32s. The line
// under a grid part is not read. So one bar can be straight 16ths for two beats and triplets for the other two.
// rolls = slots that may fire, every cyc steps (S.rolls scales p; at 0.5 the chance is p): at = the first step,
// len = the 16ths it covers, n = the notes spread evenly over them, vel and pit = loudness and semitones from the
// first note to the last. len 2, n 4 = 1/32s · len 2, n 3 = 1/16 triplets · len 1, n 3 = 1/32 triplets ·
// len 1, n 4 = 1/64s · n 0 = a gap. A fired roll replaces the steps it covers; of two that overlap the first wins.
// into(to, ...) is a slot that ends right on a target instead of sitting at a fixed step: 'snare' = every anchor (x) of
// the style's taps skeleton, wherever this style has its snare; 'bar' = every bar end. p may be a list that cycles over
// the targets (first snare, second snare ...); with more than one snare a bar the chance is shared between them.
const E8 = 'x.x.x.x.x.x.x.x.', S16 = 'xoxoxoxoxoxoxoxo';
const ACC = { x: 1, a: 0.7, o: 0.35, g: -0.22 };   // a note's letter = its weight in the gain (x 1.0, a 0.87, o 0.71, g 0.45)
const tr = (at, len, pat, pit) => ({ at, len, pat, pit: pit || null });
const ro = (at, len, n, p, vel, pit) => ({ at, len, n, p, vel: vel || [0.55, 0.9], pit: pit || [0, 0] });
const into = (to, len, n, p, vel, pit) => ({ to, len, n, p, vel: vel || [0.55, 0.9], pit: pit || [0, 0] });
const HATS = {
  free: null,   // no figure: the style's own percs table decides (loose, the source itself)
  'straight 8ths': { line: E8, rolls: [] },
  'straight 16ths': { line: S16, rolls: [] },
  '8ths with a skip': { line: 'x.x.x.xox.x.x.xo', rolls: [ro(15, 1, 2, .25)] },
  'offbeat open': { line: '..x...x...x...x.', rolls: [ro(15, 1, 2, .15)] },
  '8ths, roll into the snare': { line: E8, cyc: 32, rolls: [into('snare', 2, 4, [.6, .4], [.4, 1]), into('bar', 2, 4, [0, .5], [.45, 1])] },
  '16ths, roll into the snare': { line: S16, cyc: 32, rolls: [into('snare', 2, 4, .55, [.4, 1]), into('bar', 4, 8, [0, .3], [.35, 1])] },
  'triplet flick': { line: E8, rolls: [into('snare', 2, 3, .5, [.6, .95]), into('bar', 2, 3, .45), ro(2, 2, 3, .2), ro(10, 2, 3, .25)] },
  'triplet run': { line: S16, cyc: 32, rolls: [into('bar', 8, 12, [0, .5], [.5, 1]), ro(12, 4, 6, .4), into('snare', 2, 3, [.3, 0])] },
  'stutter 1/64': { line: E8, rolls: [ro(7, 1, 4, .5, [.5, 1]), ro(15, 1, 4, .45, [1, .5]), ro(12, 2, 0, .2), ro(11, 1, 4, .2), ro(3, 1, 3, .2)] },
  'half-bar ramp up': { line: S16, cyc: 32, rolls: [into('bar', 8, 16, [0, .6], [.3, 1], [0, 5]), into('snare', 2, 4, [.3, 0], [.4, .9])] },
  'ramp down': { line: S16, cyc: 32, rolls: [ro(12, 4, 8, .5, [1, .35], [0, -5]), ro(28, 4, 8, .5, [1, .3], [2, -5]), into('snare', 2, 4, [.25, 0])] },
  'pitch dive': { line: E8, rolls: [into('bar', 2, 6, .5, [.9, .5], [4, -3]), into('snare', 2, 6, .35, [.5, .95], [-3, 3])] },
  '32nd bursts': { line: S16, rolls: [ro(7, 1, 2, .5), ro(15, 1, 2, .5), ro(3, 1, 2, .45), ro(11, 1, 2, .45), ro(13, 1, 2, .25)] },
  'gaps and fills': { line: 'xox.xoxox.xoxo..', rolls: [into('bar', 2, 4, .6, [.4, 1]), ro(4, 2, 0, .2), ro(2, 1, 2, .3), ro(8, 1, 3, .3)] },
  // drill: the 3+3+2 of grime on the 16th grid (steps 0, 3, 6 of each half bar, the middle one softer), with triplet
  // flicks in the "2", skipped hits and a second bar that ends its own way. The snare is on step 8, then on step 28.
  'drill tresillo': { line: 'x..a..x.x..a..xg' + 'x..a..x.x..a..x.', cyc: 32, rolls: [
      into('snare', 2, 3, [.35, .45], [.5, .95]), into('bar', 2, 3, [0, .5], [.5, .95]), ro(19, 1, 2, .2)] },
  'uk drill flick': { line: 'x..a....x..a..x.' + 'x..a..x.x..a....' + 'x..a....x..a..xg' + 'x..a..x.x..a....', cyc: 64,
    grid: [tr(6, 2, 'xga'), tr(30, 2, 'xga'), tr(38, 2, 'xga'), tr(60, 4, 'xgagax')],
    rolls: [into('snare', 2, 4, [0, .3], [.4, .9]), ro(14, 1, 2, .2), ro(46, 1, 2, .2)] },
  'uk drill gallop': { line: 'x..a..x.........' + 'x..a..x.....x.ag', cyc: 32,
    grid: [tr(8, 8, 'xgax.a'), tr(24, 4, 'xag')],
    rolls: [into('bar', 2, 3, [0, .4], [.5, .95]), ro(4, 2, 3, .2, [.45, .8])] },
  'uk drill skip': { line: 'x..a..xgx.....xa' + 'x..ag.x.x..a....', cyc: 32, rolls: [
      into('bar', 2, 3, [0, .4], [.5, .95]), into('snare', 1, 2, [0, .3], [.6, .9]), ro(12, 2, 3, .2, [.8, .45])] },
  'ny drill drive': { line: 'x..x..x.x..x..x.' + 'x..x..x.x..x....', cyc: 32,
    grid: [tr(30, 2, 'gaax')],
    rolls: [into('snare', 2, 4, [.5, .4], [.4, 1]), ro(3, 1, 2, .2), ro(19, 1, 2, .2)] },
  'ny drill rolls': { line: 'x..x....x..x..x.' + 'x..x..x.x...x.x.' + 'x..x....x..x..xa' + 'x..x..x.x..x....', cyc: 64,
    grid: [tr(6, 2, 'xax'), tr(26, 2, 'gaax'), tr(38, 2, 'xax'), tr(60, 4, 'xoaoaoag', [0, -5])],
    rolls: [into('bar', 2, 4, [0, .4, 0, 0], [.4, 1]), ro(51, 1, 2, .25), ro(19, 1, 2, .2)] },
  // phonk: 8ths with a pickup before every second 8th (the Memphis tape gallop), a triplet flick into the clap
  'memphis 8ths': { line: 'x.ax.a.ax.ax.aga', rolls: [into('snare', 2, 3, .45, [.5, .95]), ro(14, 2, 3, .25, [.5, .9])] },
  // jazz: the ride's "ding, ding-a ding" in real triplet swing, beats 2 and 4 louder; the "a" is an 8th triplet late
  'jazz ride': { line: 'a.......a.......', grid: [tr(4, 4, 'x.o'), tr(12, 4, 'x.o')],
    rolls: [ro(6, 2, 3, .2, [.45, .8]), into('bar', 4, 3, [0, .35], [.5, .9])] },
  // quarters: a closed hat on every beat (reggaeton and house both keep one on the quarters)
  'quarters': { line: 'x...x...x...x...', rolls: [] },
  // reggaeton shaker: 16ths in pairs, two soft and two loud, and a 1/64 roll on the last 16th of every second bar
  'dembow shaker': { line: 'ooxxooxxooxxooxx', cyc: 32, rolls: [ro(31, 1, 4, .4, [.4, 1])] },
  // dubstep: 16ths that stop on beat 3 where the snare hits, with 16th triplet turns and a 32nd triplet run into the bar end
  'dubstep 16ths': { line: 'xoxoxoxo..xoxoxo', rolls: [ro(6, 2, 3, .25, [.5, .9]), ro(14, 2, 3, .3, [.5, .95]),
      into('bar', 2, 6, [0, .3], [.4, .95])] },
  // rage: a sparse beat on the quarters, a sextuplet roll that swells into the end of every second bar
  'sparse, phrase rolls': { line: 'x...x...x...x...' + 'x...x...x.x.....', cyc: 32, rolls: [
      into('bar', 4, 6, [0, .55], [.3, 1]), into('bar', 2, 3, [.3, 0], [.5, .9])] },
  'double time': { line: S16, cyc: 32, rolls: [ro(16, 4, 8, .5, [.6, 1]), ro(28, 4, 16, .3, [.3, 1], [0, 7]), ro(8, 2, 4, .3)] },
};
const SOURCE = 'the source itself';
const SOURCE_CURVES = { density: [[0, .55], [1, .55]], offbeat: [[0, 0], [1, 0]], repeat: [[0, .5], [1, .5]] };

// The recording's own rhythm: find the 16th grid that best fits the onsets (with a soft pull towards 100 bpm),
// turn the onsets of each kind into a histogram over the 16 steps of a bar, and rotate it so the tups fall on strong
// beats and the taps on the backbeat. fit 0..1 says how rhythmic the recording is.
function sourceRhythm(slices, sr) {
  const ev = slices.filter(s => !s.off).map(s => ({ t: s.start / sr, l: LANES.indexOf(classOf(s)), w: 0.5 + 0.5 * Math.min(1, s.strength) }));
  if (ev.length < 6) return null;
  let best = null;
  for (let bpm = 70; bpm <= 160; bpm += 0.25) {
    const st = 60 / bpm / 4;
    let re = 0, im = 0, rb = 0, ib = 0, sw = 0;
    for (const e of ev) {
      const a = 2 * Math.PI * e.t / st, b = a / 4;
      re += e.w * Math.cos(a); im += e.w * Math.sin(a); rb += e.w * Math.cos(b); ib += e.w * Math.sin(b); sw += e.w;
    }
    const fit = 0.7 * Math.hypot(re, im) / sw + 0.3 * Math.hypot(rb, ib) / sw;
    const prior = Math.exp(-Math.pow(Math.log2(bpm / 100), 2) / 0.5);
    const score = fit * (0.7 + 0.3 * prior);
    if (!best || score > best.score) best = { bpm, st, score, fit, ph: Math.atan2(im, re) };
  }
  const t0 = best.ph / (2 * Math.PI) * best.st;
  const steps = ev.map(e => Math.round((e.t - t0) / best.st));
  const M = [1, 0, .2, 0, .6, 0, .2, 0, .8, 0, .2, 0, .6, 0, .2, 0];
  let rot = 0, rs = -Infinity;
  for (let r = 0; r < 16; r++) {
    let sc = 0;
    ev.forEach((e, i) => {
      const p = (((steps[i] - r) % 16) + 16) % 16;
      sc += e.l === 0 ? 2 * M[p] : e.l === 1 ? (p === 4 || p === 12 ? 1.5 : 0) : 0.3 * M[p];
    });
    if (sc > rs) { rs = sc; rot = r; }
  }
  const hist = LANES.map(() => new Array(16).fill(0)), cnt = LANES.map(() => 0);
  ev.forEach((e, i) => { const p = (((steps[i] - rot) % 16) + 16) % 16; hist[e.l][p] += e.w; cnt[e.l]++; });
  const base = {};
  LANES.forEach((n, l) => {
    const h = hist[l], m = Math.max(...h), lo = STYLES.loose.base[n];
    base[n] = cnt[l] < 2 || m <= 0 ? lo.slice() : h.map((v, p) => Math.min(1, 0.85 * v / m + 0.15 * lo[p]));
  });
  return { bpm: Math.round(best.bpm), fit: best.fit, base };
}

function styleInfo(name, rhythm) {
  if (name === SOURCE && rhythm) return { genre: 'free', bpm: [rhythm.bpm, rhythm.bpm], swing: 0, base: rhythm.base, curves: SOURCE_CURVES, hats: ['free'], rolls: 0 };
  return STYLES[name] || STYLES.loose;
}
function styleTables(name, rhythm) { const b = styleInfo(name, rhythm).base; return LANES.map(n => b[n]); }
function styleCurves(name, rhythm) {
  const c = styleInfo(name, rhythm).curves;
  return { density: C(c.density), offbeat: C(c.offbeat), repeat: C(c.repeat) };
}

const RK = ['hit', 'rep', 'var', 'rev', 'rat', 'pit', 'hum', 'acc', 'rol'];
const MAXSTEPS = 64;

function randLane(r) {
  const o = {};
  for (const k of RK) { o[k] = new Array(MAXSTEPS); for (let s = 0; s < MAXSTEPS; s++) o[k][s] = r(); }
  return o;
}
function randAll(seed) { const r = rng(seed); return LANES.map(() => randLane(r)); }

function evalCurve(pts, x) {
  if (x <= pts[0].x) return pts[0].y;
  for (let i = 0; i + 1 < pts.length; i++) {
    const a = pts[i], b = pts[i + 1];
    if (x <= b.x) return a.y + (b.y - a.y) * ((x - a.x) / ((b.x - a.x) || 1));
  }
  return pts[pts.length - 1].y;
}

function weight(tb, l, p, o) {
  const b = tb[l];
  return (1 - o) * b[p] + o * (0.85 * b[(p + 1) % 16] + 0.15 * b[(p + 3) % 16]);
}
function prob(w, d) { return clamp01(w * 2 * d + Math.max(0, d - 0.75) * 0.6); }

// ---------- time: the grid, swing, tightness, snap ----------
// A hit's time = its place on the grid, moved by swing, plus a small error of the hand scaled by (1 - tight).
// swingPos: where step p (in 16ths, may be a fraction) falls with swing. grid 16 = every second 16th is late, by
// swing * half a step; grid 8 = every second 8th is late, by swing * one step, and the 16ths between move along
// (the time inside each pair is stretched, so nothing ever crosses). Beats never move. swing 2/3 = a triplet feel.
// tight 1 = dead on that grid; tight 0 = each hit up to LOOSE_MS early or late (always the same for the same seed).
const LOOSE_MS = 12;
function swingPos(p, swing, grid) {
  const half = grid === 8 ? 2 : 1, u = 2 * half, sh = clamp01(swing || 0) * half * 0.5;
  const b = Math.floor(p / u) * u, q = p - b;
  return b + (q < half ? q * (half + sh) / half : half + sh + (q - half) * (half - sh) / half);
}
const tightOf = S => S.tight === undefined ? 1 : clamp01(S.tight);
function hitTime(s, S, sd, hum) {
  return Math.max(0, swingPos(s, S.swing, S.swingGrid) * sd + (hum - 0.5) * 2 * (1 - tightOf(S)) * LOOSE_MS / 1000);
}
// snap: x is 0..1 across the loop, mode is one of SNAPS; returns the nearest bar, beat or 16th line
const SNAPS = ['off', 'bar', 'beat', '16th'];
function snapUnit(bars, mode) { return mode === 'bar' ? 1 / bars : mode === 'beat' ? 1 / (bars * 4) : mode === '16th' ? 1 / (bars * 16) : 0; }
function snapX(x, bars, mode) {
  const u = snapUnit(bars, mode);
  return u ? clamp01(Math.round(x / u) * u) : x;
}

const NEUTRAL = { pitch: 0, decay: 1, tone: 0, space: 0 };
function defaultState() {
  return {
    bpm: 92, bars: 4, swing: 0.32, swingGrid: 16, tight: 1, sens: 0.55, push: 1,
    style: 'boom bap', skel: 0, hat: 'straight 8ths', rolls: 0.15, tempoLock: false, kitSize: 8, kit: LANES.map(() => []),
    snd: LANES.map(() => ({ ...NEUTRAL })),
    tape: { amt: 0.6, rev: 0.12, rat: 0.12, pitch: 0, lanes: [false, true, true, true, false] },
    dirt: { amt: 0, ch: 'soft' },
    lanes: LANES.map(() => ({ db: 0, mute: false, lock: false, busy: 1 })),
    curves: styleCurves('boom bap'),
    forced: LANES.map(() => new Array(MAXSTEPS).fill(null)),
  };
}

// ---------- the kit: at most kitSize hits, good ones that differ from each other ----------
const LEN = { tups: [80, 600], taps: [60, 400], percs: [20, 200], tones: [150, 1500], texture: [200, 1600] };
const fvec = s => [Math.log2(s.feat.centroid + 50) / 14, s.feat.lowR, s.feat.flat, s.feat.conf, Math.log2(s.feat.decay + 5) / 10];
const dist = (a, b) => Math.hypot(...a.map((v, i) => v - b[i]));

// score = loud enough + typical of its kind + a clean start (not inside the tail of the hit before) + a usable length
function scoreSlices(slices) {
  const cen = {};
  for (const n of LANES) {
    const m = slices.filter(s => classOf(s) === n);
    if (!m.length) continue;
    const v = [0, 0, 0, 0, 0];
    m.forEach(s => fvec(s).forEach((x, i) => { v[i] += x / m.length; }));
    cen[n] = v;
  }
  const maxS = Math.max(1e-9, ...slices.map(s => s.strength));
  for (const s of slices) {
    const n = classOf(s), v = fvec(s), [a, b] = LEN[n], d = s.feat.dur;
    const typ = cen[n] ? Math.exp(-4 * dist(v, cen[n])) : 0.5;
    const clean = 1 - Math.min(1, (s.pre || 0) * 2);
    const len = d < a ? d / a : d > b ? b / d : 1;
    s.fv = v;
    s.score = 0.35 * (s.strength / maxS) + 0.25 * typ + 0.25 * clean + 0.15 * len;
  }
}

// keep[l] = a lane's kit that must stay (a locked lane)
function pickKit(slices, S, r, keep) {
  scoreSlices(slices);
  const cand = LANES.map(n => slices.filter(s => classOf(s) === n && !s.off));
  const q = [2, 2, 2, 1, 1].map((v, l) => Math.min(v, cand[l].length));
  let tot = q.reduce((a, b) => a + b, 0);
  for (let pass = 0; pass < 3 && tot < S.kitSize; pass++)
    for (let l = 0; l < LANES.length && tot < S.kitSize; l++) if (cand[l].length > q[l]) { q[l]++; tot++; }
  for (let l = LANES.length - 1; l >= 0 && tot > S.kitSize; l--) while (q[l] > 1 && tot > S.kitSize) { q[l]--; tot--; }
  for (let l = LANES.length - 1; l >= 0 && tot > S.kitSize; l--) while (q[l] > 0 && tot > S.kitSize) { q[l]--; tot--; }
  return LANES.map((n, l) => {
    if (keep && keep[l]) return keep[l].slice();
    const pick = cand[l].filter(s => s.fav).map(s => s.id);
    while (pick.length < q[l]) {
      let best = null, bv = -1;
      for (const s of cand[l]) {
        if (pick.includes(s.id)) continue;
        let near = 0;
        for (const id of pick) near = Math.max(near, Math.exp(-6 * dist(s.fv, slices[id].fv)));
        const v = s.score * s.score * (0.35 + 0.65 * r()) * (1 - 0.7 * near);
        if (v > bv) { bv = v; best = s; }
      }
      if (!best) break;
      pick.push(best.id);
    }
    return pick;
  });
}

function pools(slices, S) {
  return LANES.map((name, l) => {
    const ids = new Set((S.kit[l] || []).filter(id => slices[id]));
    slices.forEach(s => { if (s.fav && classOf(s) === name) ids.add(s.id); });
    return [...ids].map(id => slices[id]).filter(s => classOf(s) === name && !s.off);
  });
}

// One decision per lane and step; returns the hits with their time, slice and tape moves. The rule for a step, in
// order: a forced step, the style's anchor (the skeleton, or the hat line on the percs lane), the repeat of the bar
// before, the embellishment table. On the percs lane a fired roll of the hat figure replaces the steps it covers
// with its own faster notes (hits with roll = the note's number and of = how many). The parts of a hat line on their
// own grid (fig.grid, triplets and the like) become plain hits at their own times (hits with sub), on the straight
// grid like the notes of a roll: no swing, no tape. A forced step and the density act on them step by step.
const PERC = 2;
function buildPattern(S, R, pl, tb) {
  tb = tb || styleTables(S.style);
  const steps = S.bars * 16, sd = 60 / S.bpm / 4, dur = steps * sd;
  const st = STYLES[S.style], fig = HATS[S.hat] || null;
  const sk = st && st.skel ? st.skel[Math.min(st.skel.length - 1, Math.floor(clamp01(S.skel || 0) * st.skel.length))] : null;
  // where the hat rolls may aim: the snare = the anchors of the taps skeleton (no skeleton: the strong steps of the
  // style's taps table, and step 8 of each bar if there are none), and the bar ends
  const snares = [], barEnds = [];
  for (let s = 0; s < steps; s++) if (sk && sk[1] ? sk[1][s % sk[1].length] === 'x' : tb[1][s % 16] >= 0.8) snares.push(s);
  if (!snares.length) for (let s = 8; s < steps; s += 16) snares.push(s);
  for (let s = 16; s <= steps; s += 16) barEnds.push(s);
  const lanes = [];
  for (let l = 0; l < LANES.length; l++) {
    const on = new Array(steps), src = new Array(steps), rep = new Array(steps), hits = [];
    const RL = R[l], tapeOn = S.tape.lanes[l], pool = pl ? pl[l] : [];
    const anc = l === PERC ? fig && fig.line : sk && sk[l];
    // the parts of a hat line on their own grid: own = the steps they cover, gn = the notes that start in each step
    let own = null, gn = null;
    if (l === PERC && fig && fig.grid) {
      own = new Array(steps).fill(false); gn = new Array(steps).fill(null);
      for (let s0 = 0; s0 < steps; s0 += anc.length) for (const sg of fig.grid) {
        const n = sg.pat.length;
        for (let j = 0; j < sg.len; j++) if (s0 + sg.at + j < steps) own[s0 + sg.at + j] = true;
        for (let j = 0; j < n; j++) {
          const c = sg.pat[j], q = s0 + sg.at + j * sg.len / n, sj = Math.floor(q + 1e-9);
          if (c === '.' || sj >= steps) continue;
          (gn[sj] || (gn[sj] = [])).push({ q, c, semis: sg.pit ? sg.pit[0] + (sg.pit[1] - sg.pit[0]) * (n > 1 ? j / (n - 1) : 0) : 0, on: false });
        }
      }
    }
    const at = s => own && own[s] ? '#' : anc ? anc[s % anc.length] : '.';
    const dens = s => evalCurve(S.curves.density, (s + 0.5) / steps) * S.push * S.lanes[l].busy;
    for (let s = 0; s < steps; s++) {
      const x = (s + 0.5) / steps, p16 = s % 16, f = S.forced[l][s], a = at(s);
      if (own && own[s]) {   // a step of a grid part: each of its notes is an anchor; forced on with no note = a plain hit
        const d = dens(s);
        let any = false;
        if (gn[s]) for (const n of gn[s]) { n.on = f === 1 || (f !== 0 && RL.hit[s] < clamp01((d - 0.05) / (n.c === 'x' ? 0.2 : 0.3))); any = any || n.on; }
        on[s] = f === 1 || any; src[s] = s; rep[s] = false;
      }
      else if (f === 1 || f === 0) { on[s] = f === 1; src[s] = s; rep[s] = false; }
      else if (a !== '.') { on[s] = RL.hit[s] < clamp01((dens(s) - 0.05) / (a === 'x' ? 0.2 : 0.3)); src[s] = s; rep[s] = false; }
      else if (s >= 16 && at(s - 16) === '.' && RL.rep[s] < evalCurve(S.curves.repeat, x)) { on[s] = on[s - 16]; src[s] = src[s - 16]; rep[s] = true; }
      else {
        on[s] = RL.hit[s] < prob(weight(tb, l, p16, evalCurve(S.curves.offbeat, x)), dens(s));
        src[s] = s; rep[s] = false;
      }
    }
    const cov = new Array(steps).fill(false), rolls = [];
    if (l === PERC && fig && S.rolls > 0) {
      const rr = RL.rol || RL.hum, slots = [], cyc = fig.cyc || 16;
      for (const r of fig.rolls) if (r.to) {
        const tg = r.to === 'bar' ? barEnds : snares, share = r.to === 'bar' ? 1 : Math.max(1, tg.length / S.bars);
        tg.forEach((a, i) => { const p = Array.isArray(r.p) ? r.p[i % r.p.length] : r.p; if (a - r.len >= 0 && p > 0) slots.push([a - r.len, r, p / share]); });
      }
      for (let s0 = 0; s0 < steps; s0 += cyc) for (const r of fig.rolls) if (!r.to && s0 + r.at + r.len <= steps) slots.push([s0 + r.at, r, r.p]);
      slots.sort((a, b) => Math.floor(a[0] / cyc) - Math.floor(b[0] / cyc));   // cycle by cycle; the aimed rolls first, then the figure's own order
      for (const [s, r, p] of slots) {
        let go = rr[s] < clamp01(p * S.rolls * 2) * clamp01((dens(s) - 0.05) / 0.2);
        for (let j = 0; go && j < r.len; j++) if (cov[s + j]) go = false;
        if (!go) continue;
        for (let j = 0; j < r.len; j++) {
          const f = S.forced[l][s + j];
          if (r.n === 0 && f === 1) { on[s + j] = true; continue; }   // a step forced on stays a plain hit inside a gap
          cov[s + j] = true; on[s + j] = r.n > 0 && f !== 0;
        }
        rolls.push([s, r]);
      }
    }
    for (let s = 0; s < steps; s++) {
      if (!on[s] || cov[s]) continue;
      if (own && own[s] && gn[s]) {   // the notes of a grid part, at their own places inside the step (sub: 1 on the 16th line, 2 off it)
        const slice = pool.length ? pool[Math.floor(RL.var[s] * pool.length)] : null;
        const off = (RL.hum[s] - 0.5) * 2 * (1 - tightOf(S)) * LOOSE_MS / 1000;
        for (const n of gn[s]) if (n.on) hits.push({
          s, t: Math.max(0, n.q * sd + off), rep: false, forced: S.forced[l][s] === 1, slice,
          gain: Math.max(0.2, 0.55 + 0.45 * ACC[n.c] + (RL.acc[s] - 0.5) * 0.25),
          rev: false, rat: 1, rate: Math.pow(2, n.semis / 12), semis: Math.round(n.semis), sub: Math.abs(n.q - s) < 1e-6 ? 1 : 2 });
        continue;
      }
      const k = src[s], ak = at(k);
      const w = ACC[ak] !== undefined ? ACC[ak] : Math.min(1, weight(tb, l, k % 16, evalCurve(S.curves.offbeat, (k + 0.5) / steps)));
      const amt = tapeOn ? S.tape.amt : 0;
      const semis = Math.round((RL.pit[k] - 0.5) * 2 * S.tape.pitch * amt);
      const t = hitTime(s, S, sd, RL.hum[k]);
      hits.push({
        s, t, rep: rep[s], forced: S.forced[l][s] === 1,
        slice: pool.length ? pool[Math.floor(RL.var[k] * pool.length)] : null,
        gain: Math.max(0.2, 0.55 + 0.45 * w + (RL.acc[k] - 0.5) * 0.25),
        // the main hits of the style (an x of the skeleton on tups and taps) are never cut up by the stutter
        rev: RL.rev[k] < S.tape.rev * amt, rat: l <= 1 && ak === 'x' ? 1 : RL.rat[k] < S.tape.rat * amt ? (RL.rat[k] < S.tape.rat * amt * 0.4 ? 3 : 2) : 1,
        rate: Math.pow(2, semis / 12), semis,
      });
    }
    for (const [s, r] of rolls) {
      const slice = pool.length ? pool[Math.floor(RL.var[s] * pool.length)] : null;
      for (let j = 0; j < r.n; j++) {
        const u = r.n > 1 ? j / (r.n - 1) : 0, q = s + j * r.len / r.n, sj = Math.floor(q + 1e-9);
        if (S.forced[l][sj] === 0) continue;
        const semis = r.pit[0] + (r.pit[1] - r.pit[0]) * u;
        hits.push({ s: sj, t: q * sd, rep: false, forced: false, slice, gain: Math.max(0.15, r.vel[0] + (r.vel[1] - r.vel[0]) * u),
          rev: false, rat: 1, rate: Math.pow(2, semis / 12), semis: Math.round(semis), roll: j + 1, of: r.n });
      }
    }
    if (rolls.length) hits.sort((a, b) => a.t - b.t);
    lanes.push({ on, rep, hits });
  }
  return { steps, sd, dur, lanes };
}

// How hard one hit thumps, 0..1: the low end of its slice as it is played (pitch moves it, a short decay cuts it),
// times how loud it comes out (hit gain and lane level), times where it falls in the bar. Both gates must open: a thin
// hit is 0 however loud, a quiet hit is 0 however low. A reversed hit has no attack at its start, so 0; the notes
// of a hat roll and of a hat line's own grid (triplets) are 0 too. Low end that only rang on from the hit before (a hat cut out of a kick's tail) does not
// count: lowNew.
function thump(h, l, S) {
  const L = S.lanes[l], sn = S.snd[l] || NEUTRAL;
  if (!h.slice || h.rev || h.roll || h.sub || L.mute) return 0;
  const rate = h.rate * Math.pow(2, sn.pitch / 12);
  const kept = Math.sqrt(Math.min(1, sn.decay * Math.max(1, h.slice.feat.dur / 120)));
  const low = lowAt(h.slice, 160 / rate) * kept * Math.sqrt(h.slice.feat.lowNew ?? 1);
  const level = h.gain * Math.pow(10, L.db / 20);
  const beat = h.s % 16 === 0 ? 1 : h.s % 4 === 0 ? 0.9 : h.s % 2 === 0 ? 0.6 : 0.4;
  return clamp01((low - 0.2) / 0.4) * clamp01((level - 0.35) / 0.6) * beat;
}

function playInto(out, data, rate, start, maxLen, g, fade) {
  const N = out.length;
  const len = Math.min(Math.floor((data.length - 1) / rate), maxLen);
  const fo = Math.max(1, Math.min(len >> 1, fade || 240));
  let idx = ((start % N) + N) % N;
  for (let i = 0; i < len; i++) {
    const pos = i * rate, i0 = pos | 0, fr = pos - i0;
    const v = data[i0] + (data[i0 + 1] - data[i0]) * fr;
    out[idx] += v * g * (i > len - fo ? (len - i) / fo : 1);
    if (++idx === N) idx = 0;
  }
}

// one stem per lane; the loop wraps, so tails at the end ring into the start. Per lane sound: pitch, decay, tone.
// cache (optional): one { key, out } per lane; a lane whose hits and sound did not change is not rendered again
function renderStems(pat, sr, S, cache) {
  const N = Math.max(1, Math.round(pat.dur * sr));
  return pat.lanes.map((ln, l) => {
    const hs = ln.hits.filter(h => h.slice), sn = (S && S.snd[l]) || NEUTRAL;
    let key = null;
    if (cache) {
      key = N + '|' + sn.pitch + ',' + sn.decay + ',' + sn.tone + '|' + hs.map(h => `${h.s},${h.t.toFixed(5)},${h.slice.id},${h.gain.toFixed(4)},${h.rev ? 1 : 0},${h.rat},${h.rate}`).join(';');
      if (cache[l] && cache[l].key === key) return cache[l].out;
    }
    const out = new Float32Array(N);
    const pr = Math.pow(2, sn.pitch / 12);
    for (let i = 0; i < hs.length; i++) {
      const h = hs[i], next = i + 1 < hs.length ? hs[i + 1].t : hs[0].t + pat.dur;
      const room = LANES[l] === 'texture' ? 1e9 : Math.max(0.02, next - h.t);
      const data = h.rev ? h.slice.rev : h.slice.data, rate = h.rate * pr;
      const keep = Math.round(data.length / rate * sn.decay);
      const fade = sn.decay < 1 ? Math.round(keep * 0.45) : 240;
      if (h.rat > 1) {
        const sub = Math.min(room, pat.sd) / h.rat;
        for (let j = 0; j < h.rat; j++)
          playInto(out, data, rate, Math.round((h.t + j * sub) * sr), Math.min(keep, Math.round(sub * sr)), h.gain * Math.pow(0.82, j), fade);
      } else playInto(out, data, rate, Math.round(h.t * sr), Math.min(keep, Math.round(room * sr)), h.gain, fade);
    }
    if (sn.tone) tilt(out, sn.tone, sr);
    if (cache) cache[l] = { key, out };
    return out;
  });
}

// tone: below 0 darker (towards a 700 Hz low-pass), above 0 brighter (adds the part above 2.5 kHz)
function tilt(x, t, sr) {
  const f = t < 0 ? 700 : 2500, a = Math.exp(-2 * Math.PI * f / sr);
  let y = 0;
  for (let pass = 0; pass < 2; pass++) for (let i = 0; i < x.length; i++) {   // first pass settles the loop wrap
    y = (1 - a) * x[i] + a * y;
    if (pass) x[i] = t < 0 ? x[i] + (y - x[i]) * -t : x[i] + (x[i] - y) * t * 1.5;
  }
}

// a small room for the sends (Schroeder: 6 combs, 3 all-passes), run twice so the loop's tail wraps
function room(x, sr) {
  const N = x.length, out = new Float32Array(N), k = sr / 44100;
  const combs = [1116, 1188, 1277, 1356, 1422, 1491].map(d => ({ b: new Float32Array(Math.round(d * k)), i: 0, f: 0 }));
  const aps = [556, 441, 341].map(d => ({ b: new Float32Array(Math.round(d * k)), i: 0 }));
  const pre = Math.min(N, Math.round(1.6 * sr));   // warm up on the end of the loop, so the tail wraps into the start
  for (let j = N - pre; j < N + N; j++) {
    const pass = j >= N ? 1 : 0, n = pass ? j - N : j;
    const v0 = x[n] * 0.03;
    let y = 0;
    for (const c of combs) {
      const v = c.b[c.i];
      c.f = v * 0.75 + c.f * 0.25;
      c.b[c.i] = v0 + c.f * 0.82;
      if (++c.i === c.b.length) c.i = 0;
      y += v;
    }
    for (const a of aps) {
      const v = a.b[a.i], o = v - y;
      a.b[a.i] = y + v * 0.5;
      if (++a.i === a.b.length) a.i = 0;
      y = o;
    }
    if (pass) out[n] = y;
  }
  return out;
}

function mix(stems, S, sr, noRoom) {
  const N = stems[0].length, out = new Float32Array(N), send = new Float32Array(N);
  let any = false;
  stems.forEach((st, l) => {
    const L = S.lanes[l];
    if (L.mute) return;
    const g = Math.pow(10, L.db / 20) * 0.7, sp = S.snd[l].space;
    for (let i = 0; i < N; i++) out[i] += st[i] * g;
    if (sp > 0) { any = true; for (let i = 0; i < N; i++) send[i] += st[i] * g * sp; }
  });
  if (any && !noRoom) { const w = room(send, sr || 48000); for (let i = 0; i < N; i++) out[i] += w[i]; }
  const a = S.dirt.amt;
  if (a > 0) {
    const k = 1 + a * 9, n = Math.tanh(k);
    for (let i = 0; i < N; i++) {
      const v = out[i] * k;
      out[i] = S.dirt.ch === 'hard' ? Math.max(-1, Math.min(1, v)) * 0.9
        : S.dirt.ch === 'fold' ? Math.sin(v * Math.PI / 2) * 0.8 : Math.tanh(v) / n;
    }
  }
  let pk = 0;
  for (let i = 0; i < N; i++) pk = Math.max(pk, Math.abs(out[i]));
  if (pk > 0.89) { const g = 0.89 / pk; for (let i = 0; i < N; i++) out[i] *= g; }   // one static gain, never a pump
  return { out, peak: Math.min(pk, 0.89) };
}

// sound dice: per lane pitch, decay, tone and space; amt 0..1 scales how far from neutral
function soundDice(r, amt, lanes) {
  const PITCH = [0, 0, 0, 0, -2, 2, -1, 1, -5, 5, -7, 7, -12];
  return LANES.map((n, l) => {
    if (lanes && lanes[l]) return { ...lanes[l] };
    const p = PITCH[Math.floor(r() * PITCH.length)];
    return {
      pitch: Math.round(p * (n === 'tups' ? 0.3 : 1) * amt),
      decay: Math.max(0.15, 1 - r() * (n === 'texture' ? 0.4 : 0.75) * amt),
      tone: Math.round((r() - 0.5) * 1.6 * amt * 100) / 100,
      space: r() < 0.5 ? 0 : Math.round(r() * (n === 'tups' ? 0.15 : 0.6) * amt * 100) / 100,
    };
  });
}

// ---------- built-in demo sources (so the page works without a file) ----------
function biquad(type, f, q, sr) {
  const w = 2 * Math.PI * f / sr, c = Math.cos(w), al = Math.sin(w) / (2 * q);
  let b0, b1, b2;
  if (type === 'bp') { b0 = al; b1 = 0; b2 = -al; }
  else if (type === 'hp') { b0 = (1 + c) / 2; b1 = -(1 + c); b2 = (1 + c) / 2; }
  else { b0 = (1 - c) / 2; b1 = 1 - c; b2 = (1 - c) / 2; }
  const a0 = 1 + al;
  return { b0: b0 / a0, b1: b1 / a0, b2: b2 / a0, a1: -2 * c / a0, a2: (1 - al) / a0, x1: 0, x2: 0, y1: 0, y2: 0 };
}
function bq(f, v) {
  const y = f.b0 * v + f.b1 * f.x1 + f.b2 * f.x2 - f.a1 * f.y1 - f.a2 * f.y2;
  f.x2 = f.x1; f.x1 = v; f.y2 = f.y1; f.y1 = y;
  return y;
}

const DEMOS = {
  kitchen: { seed: 6, w: { tups: .24, taps: .22, percs: .3, tones: .14, texture: .1 } },
  'junk drawer': { seed: 23, w: { tups: .16, taps: .2, percs: .36, tones: .2, texture: .08 } },
};

function demoSource(name, sr) {
  const D = DEMOS[name], r = rng(D.seed), dur = 8, N = Math.round(dur * sr), x = new Float32Array(N);
  const truth = [];
  const room = biquad('lp', 900, 0.7, sr);
  for (let i = 0; i < N; i++) x[i] = bq(room, r() * 2 - 1) * 0.004;
  const notes = [523.25, 587.33, 659.25, 783.99, 880, 440];
  const gen = {
    tups(o) {
      const f0 = 42 + r() * 22, dk = 0.11 + r() * 0.12, L = Math.round(0.4 * sr);
      let ph = 0;
      for (let i = 0; i < L && o + i < N; i++) {
        const t = i / sr, f = f0 + f0 * 3.2 * Math.exp(-t / 0.03);
        ph += 2 * Math.PI * f / sr;
        x[o + i] += Math.sin(ph) * Math.exp(-t / dk) * (0.8 + r() * 0.02) + (i < sr * 0.002 ? (r() * 2 - 1) * 0.25 : 0);
      }
    },
    taps(o) {
      const bp = biquad('bp', 1100 + r() * 1700, 0.9, sr), dk = 0.04 + r() * 0.05, fb = 170 + r() * 70, L = Math.round(0.3 * sr);
      for (let i = 0; i < L && o + i < N; i++) {
        const t = i / sr;
        x[o + i] += bq(bp, r() * 2 - 1) * 1.6 * Math.exp(-t / dk) + Math.sin(2 * Math.PI * fb * t) * 0.45 * Math.exp(-t / 0.025);
      }
    },
    percs(o) {
      const hp = biquad('hp', 6000 + r() * 2000, 0.7, sr), dk = 0.008 + r() * 0.012, L = Math.round(0.09 * sr);
      const ps = [3700 + r() * 400, 5200 + r() * 600, 7900 + r() * 900];
      for (let i = 0; i < L && o + i < N; i++) {
        const t = i / sr;
        let m = 0;
        for (const p of ps) m += Math.sin(2 * Math.PI * p * t);
        x[o + i] += bq(hp, r() * 2 - 1) * 0.9 * Math.exp(-t / dk) + m * 0.08 * Math.exp(-t / 0.02);
      }
    },
    tones(o) {
      const f = notes[Math.floor(r() * notes.length)], dk = 0.25 + r() * 0.2, L = Math.round(1.0 * sr);
      for (let i = 0; i < L && o + i < N; i++) {
        const t = i / sr, a = Math.min(1, t / 0.003) * Math.exp(-t / dk);
        x[o + i] += (Math.sin(2 * Math.PI * f * t) + 0.25 * Math.sin(4 * Math.PI * f * t) + 0.08 * Math.sin(6 * Math.PI * f * t)) * 0.55 * a;
      }
    },
    texture(o) {
      const L = Math.round((0.55 + r() * 0.3) * sr);
      let lp = biquad('lp', 400, 0.8, sr);
      for (let i = 0; i < L && o + i < N; i++) {
        const t = i / sr;
        if (i % 64 === 0) { const c = lp; lp = biquad('lp', 400 + 3200 * (i / L), 0.8, sr); Object.assign(lp, { x1: c.x1, x2: c.x2, y1: c.y1, y2: c.y2 }); }
        x[o + i] += bq(lp, r() * 2 - 1) * 1.2 * (1 - Math.exp(-t / 0.03)) * Math.exp(-t / 0.28);
      }
    },
  };
  let t = 0.15;
  while (t < dur - 1.0) {
    let u = r(), type = 'taps';
    for (const k of LANES) { if (u < D.w[k]) { type = k; break; } u -= D.w[k]; }
    gen[type](Math.round(t * sr));
    truth.push({ t, type });
    t += 0.17 + r() * 0.32 + (type === 'tones' || type === 'texture' ? 0.45 : 0);
  }
  normalize(x);
  return { x, truth };
}

function normalize(x) {
  let p = 0;
  for (let i = 0; i < x.length; i++) p = Math.max(p, Math.abs(x[i]));
  if (p > 0) for (let i = 0; i < x.length; i++) x[i] /= p;
  return x;
}

// ---------- WAV (24-bit mono) ----------
function wav24(x, sr) {
  const n = x.length, buf = new ArrayBuffer(44 + n * 3), v = new DataView(buf);
  const str = (o, s) => { for (let i = 0; i < s.length; i++) v.setUint8(o + i, s.charCodeAt(i)); };
  str(0, 'RIFF'); v.setUint32(4, 36 + n * 3, true); str(8, 'WAVE'); str(12, 'fmt ');
  v.setUint32(16, 16, true); v.setUint16(20, 1, true); v.setUint16(22, 1, true); v.setUint32(24, sr, true);
  v.setUint32(28, sr * 3, true); v.setUint16(32, 3, true); v.setUint16(34, 24, true); str(36, 'data'); v.setUint32(40, n * 3, true);
  for (let i = 0, o = 44; i < n; i++, o += 3) {
    const s = Math.max(-8388608, Math.min(8388607, Math.round(x[i] * 8388607)));
    v.setUint8(o, s & 255); v.setUint8(o + 1, (s >> 8) & 255); v.setUint8(o + 2, (s >> 16) & 255);
  }
  return buf;
}

// ---------- out: the stems, the kit, MIDI, a zip ----------
// One stem per lane as it sits in the mix before the dirt: the lane's level, its own share of the room, and the one
// static gain of the mix. All have the loop's exact length and start at bar 1, so with no dirt the unmuted stems add
// up to the mix sample for sample. A muted lane is still rendered (at its level) but left out of the gain.
function laneStems(stems, S, sr) {
  const N = stems[0].length, sum = new Float32Array(N);
  const outs = stems.map((st, l) => {
    const L = S.lanes[l], g = Math.pow(10, L.db / 20) * 0.7, sp = S.snd[l].space, out = new Float32Array(N);
    for (let i = 0; i < N; i++) out[i] = st[i] * g;
    if (sp > 0) {
      const send = new Float32Array(N);
      for (let i = 0; i < N; i++) send[i] = out[i] * sp;
      const w = room(send, sr || 48000);
      for (let i = 0; i < N; i++) out[i] += w[i];
    }
    if (!L.mute) for (let i = 0; i < N; i++) sum[i] += out[i];
    return out;
  });
  let pk = 0;
  for (let i = 0; i < N; i++) pk = Math.max(pk, Math.abs(sum[i]));
  const k = pk > 0.89 ? 0.89 / pk : 1;
  if (k !== 1) for (const o of outs) for (let i = 0; i < N; i++) o[i] *= k;
  return { stems: outs, gain: k };
}

// one kit hit as a one-shot with its lane's sound in it (pitch, decay, tone): what a sampler pad should play
function renderHit(sl, sn, sr) {
  sn = sn || NEUTRAL;
  const rate = Math.pow(2, sn.pitch / 12), keep = Math.round(sl.data.length / rate * sn.decay);
  const out = new Float32Array(Math.max(1, Math.min(Math.floor((sl.data.length - 1) / rate), keep)));
  playInto(out, sl.data, rate, 0, keep, 1, sn.decay < 1 ? Math.round(keep * 0.45) : 240);
  if (sn.tone) tilt(out, sn.tone, sr);
  return out;
}

// The kit as a list of pads: every hit of every lane's pool, in lane order, with the MIDI note it plays on.
// mode 'pads' (default): C1 (36) and up without gaps, the order a Drum Rack fills its pads when the files are dropped
// on C1 together. mode 'gm': General MIDI drum notes per kind (kick 36, snare 38 / 39, hats 42 / 46, toms for the
// tones, cymbals for the texture). name = "01 tups kick C1.wav": the pad's number, the lane, the plain drum, the note.
const NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const noteName = n => NOTE_NAMES[n % 12] + (Math.floor(n / 12) - 2);   // 36 = C1, the way Ableton and Bitwig count
const GM = { tups: [36, 35], taps: [38, 39, 40, 37], percs: [42, 46, 44], tones: [45, 47, 48, 50, 43, 41], texture: [49, 51, 52, 55, 57] };
const KIT_HINT = { tups: 'kick', taps: 'snare', percs: 'hat', tones: 'tone', texture: 'fx' };
function kitMap(pl, mode) {
  const used = new Set(), out = [];
  pl.forEach((p, l) => p.forEach((slice, j) => {
    let note = mode === 'gm' ? GM[LANES[l]][j] : 36 + out.length;
    if (note === undefined || used.has(note)) { note = 60; while (used.has(note)) note++; }
    used.add(note);
    out.push({ slice, lane: l, idx: out.length, note,
      name: `${String(out.length + 1).padStart(2, '0')} ${LANES[l]} ${KIT_HINT[LANES[l]]} ${noteName(note)}.wav` });
  }));
  return out;
}

// The pattern as notes: one per hit, on its kit pad's note, at the hit's own time (swing and the loose hand are in
// it), velocity from its gain. A stutter and a hat roll become real short notes. What MIDI cannot say is left out:
// reversed hits and the pitch moves of the tape and of the rolls play as plain hits. ppq 480: a 16th = 120 ticks.
function midiNotes(pat, kit, ppq) {
  ppq = ppq || 480;
  const tps = ppq / 4 / pat.sd, total = pat.steps * ppq / 4, noteOf = new Map(kit.map(k => [k.slice.id, k.note]));
  const all = [];
  pat.lanes.forEach((ln, l) => {
    const hs = ln.hits.filter(h => h.slice && noteOf.has(h.slice.id));
    hs.forEach((h, i) => {
      const next = i + 1 < hs.length ? hs[i + 1].t : hs[0].t + pat.dur;
      const n = h.rat > 1 ? h.rat : 1, sub = Math.min(Math.max(0.02, next - h.t), pat.sd) / n;
      for (let j = 0; j < n; j++) all.push({
        tick: Math.min(total - 1, Math.max(0, Math.round((h.t + j * sub) * tps))), len: Math.max(1, Math.round(sub * tps)),
        note: noteOf.get(h.slice.id), vel: Math.max(1, Math.min(127, Math.round(h.gain * Math.pow(0.82, j) * 127))), lane: l, s: h.s,
      });
    });
  });
  all.sort((a, b) => a.tick - b.tick || a.note - b.note || b.vel - a.vel);
  const out = [], last = {};
  for (const n of all) {   // one note per pad at a time: the same pad twice on one tick keeps the louder, a long note ends where the next starts
    const p = last[n.note];
    if (p && p.tick === n.tick) continue;
    if (p && p.tick + p.len > n.tick) p.len = n.tick - p.tick;
    n.len = Math.min(n.len, total - n.tick);
    last[n.note] = n; out.push(n);
  }
  return { notes: out, ppq, total };
}

// a standard MIDI file, type 0: one track, the drum channel (10), with the name, the tempo and 4/4 at the start and
// the end of track exactly at the loop's end, so the clip comes in with the loop's length
function midiFile(m, bpm, name) {
  const ev = [];
  for (const n of m.notes) { ev.push([n.tick, 1, 0x99, n.note, n.vel]); ev.push([n.tick + n.len, 0, 0x89, n.note, 64]); }
  ev.sort((a, b) => a[0] - b[0] || a[1] - b[1]);
  const b = [], vlq = v => { const o = [v & 127]; while ((v >>= 7)) o.unshift((v & 127) | 128); b.push(...o); };
  const nm = Array.from(String(name || 'tupstaps'), c => c.charCodeAt(0) & 127).slice(0, 100), us = Math.round(60e6 / bpm);
  b.push(0, 0xff, 0x03, nm.length, ...nm);
  b.push(0, 0xff, 0x51, 3, (us >> 16) & 255, (us >> 8) & 255, us & 255);
  b.push(0, 0xff, 0x58, 4, 4, 2, 24, 8);
  let at = 0;
  for (const e of ev) { vlq(e[0] - at); at = e[0]; b.push(e[2], e[3], e[4]); }
  vlq(Math.max(0, m.total - at)); b.push(0xff, 0x2f, 0);
  const out = new Uint8Array(22 + b.length), v = new DataView(out.buffer);
  out.set([0x4d, 0x54, 0x68, 0x64], 0); v.setUint32(4, 6); v.setUint16(8, 0); v.setUint16(10, 1); v.setUint16(12, m.ppq);
  out.set([0x4d, 0x54, 0x72, 0x6b], 14); v.setUint32(18, b.length); out.set(b, 22);
  return out;
}

// a .zip with the files stored as they are (no compression: audio does not shrink much anyway).
// files = [{ name, data: Uint8Array or ArrayBuffer }]; when = the date written into the entries
let CRC = null;
function crc32(u) {
  if (!CRC) { CRC = new Uint32Array(256); for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; CRC[n] = c; } }
  let c = 0xffffffff;
  for (let i = 0; i < u.length; i++) c = CRC[(c ^ u[i]) & 255] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}
function zipStore(files, when) {
  const d = when || new Date(2026, 0, 1), enc = new TextEncoder();
  const time = (d.getHours() << 11) | (d.getMinutes() << 5) | (d.getSeconds() >> 1), date = ((d.getFullYear() - 1980) << 9) | ((d.getMonth() + 1) << 5) | d.getDate();
  const fs = files.map(f => { const data = f.data instanceof Uint8Array ? f.data : new Uint8Array(f.data); return { name: enc.encode(f.name), data, crc: crc32(data) }; });
  const size = fs.reduce((n, f) => n + 30 + 46 + 2 * f.name.length + f.data.length, 22);
  const out = new Uint8Array(size), v = new DataView(out.buffer);
  let o = 0;
  const head = (f, central, at) => {   // the shared part of the local and the central header
    v.setUint32(o, central ? 0x02014b50 : 0x04034b50, true); o += 4;
    if (central) { v.setUint16(o, 20, true); o += 2; }
    v.setUint16(o, 20, true); v.setUint16(o + 2, 0x0800, true); v.setUint16(o + 4, 0, true); v.setUint16(o + 6, time, true); v.setUint16(o + 8, date, true);
    v.setUint32(o + 10, f.crc, true); v.setUint32(o + 14, f.data.length, true); v.setUint32(o + 18, f.data.length, true);
    v.setUint16(o + 22, f.name.length, true); v.setUint16(o + 24, 0, true); o += 26;
    if (central) { v.setUint16(o, 0, true); v.setUint16(o + 2, 0, true); v.setUint16(o + 4, 0, true); v.setUint32(o + 6, 0, true); v.setUint32(o + 10, at, true); o += 14; }
    out.set(f.name, o); o += f.name.length;
  };
  for (const f of fs) { f.at = o; head(f, false); out.set(f.data, o); o += f.data.length; }
  const cd = o;
  for (const f of fs) head(f, true, f.at);
  v.setUint32(o, 0x06054b50, true); v.setUint16(o + 4, 0, true); v.setUint16(o + 6, 0, true); v.setUint16(o + 8, fs.length, true); v.setUint16(o + 10, fs.length, true);
  v.setUint32(o + 12, o - cd, true); v.setUint32(o + 16, cd, true); v.setUint16(o + 20, 0, true);
  return out;
}

G.TT = { LANES, HUE, BLURB, HINT, thump, lowAt, features, HATS, GENRES, MAXSTEPS, rng, analyze, classOf, classify, defaultState, randAll, randLane, RK, evalCurve,
  buildPattern, renderStems, mix, pools, demoSource, DEMOS, normalize, wav24, weight, blockEnv,
  STYLES, SOURCE, sourceRhythm, styleInfo, styleTables, styleCurves, scoreSlices, pickKit, soundDice, NEUTRAL,
  swingPos, hitTime, LOOSE_MS, SNAPS, snapUnit, snapX, laneStems, renderHit, kitMap, noteName, midiNotes, midiFile, zipStore, crc32 };
})(typeof window !== 'undefined' ? window : globalThis);
