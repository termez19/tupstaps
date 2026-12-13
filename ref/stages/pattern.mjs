// pattern: buildPattern on recorded inputs (state S, seed, pools as slice ids, style name, the rhythm for the SOURCE style).
// A matrix of about 2300 cases (a deterministic sample of styles x hat figures x skel x seeds x rolls x bars) plus special
// cases (every hat figure at rolls 1 and 4 bars, forced steps, tight and swing on 8ths, push and busy, tape, empty pools,
// tapeOn per lane) and T.thump of every hit for 200 cases. See ref/docs/pattern.md.
import { ANALYSIS_SENS, analyzeCached } from '../lib/slicecache.mjs';

const SR = 48000, SOURCE_NAME = 'kitchen', SENS = ANALYSIS_SENS[1];   // 0.55
const BATCH_BYTES = 4.5e6;
const PER_COMBO = 18;      // matrix cases per (style, hat figure) pair
const THUMP_EVERY = 10, THUMP_CASES = 200;

// slice metadata as in the analysis stage result (the slices array), data in one f32 file
const meta = (s, off) => ({ id: s.id, start: s.start, end: s.end, strength: s.strength, pre: s.pre, auto: s.auto, cls: s.cls, off: s.off, fav: s.fav, feat: s.feat, dataOffset: off, dataLength: s.data.length });

// compact pattern (the same in the render and bytes stages): hit = [s, t, rep, forced, slice id or null, gain, rev, rat, rate, semis, roll, of, sub]
// booleans are 0/1, absent roll / of / sub are 0
const hit = (h) => [h.s, h.t, h.rep ? 1 : 0, h.forced ? 1 : 0, h.slice ? h.slice.id : null, h.gain, h.rev ? 1 : 0, h.rat, h.rate, h.semis, h.roll || 0, h.of || 0, h.sub || 0];
const encPattern = (p) => ({ steps: p.steps, sd: p.sd, dur: p.dur, lanes: p.lanes.map((ln) => ({ on: ln.on.map((v) => (v ? 1 : 0)), rep: ln.rep.map((v) => (v ? 1 : 0)), hits: ln.hits.map(hit) })) });

export default {
  kind: 'pattern',
  run(ctx) {
    const T = ctx.T;
    const LANES = T.LANES;

    // ---- the slices (kitchen 48000, sens 0.55) and the two kits
    const base = analyzeCached(ctx, SOURCE_NAME, SR, SENS);
    let total = 0;
    for (const s of base) total += s.data.length;
    const data = new Float32Array(total);
    const metaList = [];
    let dataAt = 0;
    for (const s of base) { data.set(s.data, dataAt); metaList.push(meta(s, dataAt)); dataAt += s.data.length; }
    const slicesFile = ctx.writeJson('pattern.slices.json', { source: SOURCE_NAME, sr: SR, sens: SENS, slices: metaList });
    const dataFile = ctx.writeF32('pattern.slices.data.f32', data);
    const kitOf = (kitSize, seed) => {
      const sl = base.map((s) => ({ ...s }));   // pickKit writes fv and score
      const S0 = { kitSize };
      const kit = T.pickKit(sl, S0, T.rng(seed));
      return { kit, pools: T.pools(sl, { kit }), kitSize };
    };
    const KITS = { A: kitOf(8, 1), B: kitOf(3, 3), none: { kit: LANES.map(() => []), pools: LANES.map(() => []), kitSize: 8 } };
    // one lane empty: percs
    KITS.noPercs = { kit: KITS.A.kit.map((k, l) => (l === 2 ? [] : k)), pools: KITS.A.pools.map((p, l) => (l === 2 ? [] : p)), kitSize: 8 };
    KITS.onlyKick = { kit: KITS.A.kit.map((k, l) => (l === 0 ? k : [])), pools: KITS.A.pools.map((p, l) => (l === 0 ? p : [])), kitSize: 8 };

    // ---- the recorded rhythm for the SOURCE style
    const rhythm = T.sourceRhythm(base.map((s) => ({ ...s })), SR);
    if (!rhythm) throw new Error('pattern: sourceRhythm gave null');
    const rhythmFile = ctx.writeJson('pattern.rhythm.json', { from: { source: SOURCE_NAME, sr: SR, sens: SENS }, rhythm });

    const STYLE_NAMES = Object.keys(T.STYLES), ALL_STYLES = [...STYLE_NAMES, T.SOURCE];
    const HAT_NAMES = Object.keys(T.HATS);
    const REAL_HATS = HAT_NAMES.filter((h) => h !== 'free');

    // ---- state of one case
    function mkState(o) {
      const S = T.defaultState();
      const info = T.styleInfo(o.style, rhythm);
      S.style = o.style; S.hat = o.hat; S.skel = o.skel; S.rolls = o.rolls; S.bars = o.bars;
      S.bpm = o.bpm !== undefined ? o.bpm : o.style === T.SOURCE ? info.bpm[0] : Math.round((info.bpm[0] + info.bpm[1]) / 2);
      S.swing = o.swing !== undefined ? o.swing : info.swing;
      S.swingGrid = o.swingGrid || 16;
      if ('tight' in o) { if (o.tight === undefined) delete S.tight; else S.tight = o.tight; }
      S.push = o.push !== undefined ? o.push : 1;
      if (o.busy) o.busy.forEach((b, l) => { S.lanes[l].busy = b; });
      if (o.tape) Object.assign(S.tape, o.tape);
      S.curves = T.styleCurves(o.style, rhythm);
      const K = KITS[o.kit || 'A'];
      S.kitSize = K.kitSize; S.kit = K.kit.map((k) => k.slice());
      if (o.forced) {
        const steps = o.bars * 16, r = T.rng(o.forced.seed);
        for (let l = 0; l < 5; l++) {
          if (o.forced.lanes && !o.forced.lanes.includes(l)) continue;
          for (let s = 0; s < steps; s++) { const v = r(); S.forced[l][s] = v < o.forced.on ? 1 : v < o.forced.on + o.forced.off ? 0 : null; }
        }
        if (o.forced.set) for (const [l, s, v] of o.forced.set) S.forced[l][s] = v;
      }
      if (o.snd) S.snd = o.snd;
      if (o.laneSet) o.laneSet.forEach((ls, l) => Object.assign(S.lanes[l], ls));
      return S;
    }

    const records = [];   // { id, params, rec, source }
    function add(id, o, group) {
      const S = mkState(o);
      const K = KITS[o.kit || 'A'];
      const seed = o.seed, R = T.randAll(seed);
      const isSource = o.style === T.SOURCE;
      const tb = T.styleTables(S.style, rhythm);
      const poolObjs = K.pools;
      const pat = T.buildPattern(S, R, poolObjs, tb);
      const rec = {
        id, style: o.style, seed, rhythm: isSource, S,
        pools: poolObjs.map((p) => p.map((s) => s.id)),
        out: encPattern(pat),
      };
      if (o.thump) {
        rec.thump = pat.lanes.map((ln, l) => ln.hits.map((h) => T.thump(h, l, S)));
      }
      records.push({ id, rec, isSource, group, params: { style: o.style, hat: o.hat, skel: o.skel, seed, rolls: o.rolls, bars: o.bars, group, thump: !!o.thump } });
    }

    /* ---------------- the matrix ---------------- */
    let thumpLeft = THUMP_CASES, thumpCount = 0;
    const THUMP_STEP = () => (thumpCount++ % THUMP_EVERY === 5 && thumpLeft > 0 ? (thumpLeft--, true) : false);
    const SKELS = [0, 0.34, 0.67, 0.99], SEEDS = [2, 7], ROLLS = [0, 0.5, 1], BARS = [1, 2, 4];
    const TIGHTS = [1, 1, 0.5, 0];
    let mi = 0;
    ALL_STYLES.forEach((style, si) => {
      const info = style === T.SOURCE ? { hats: ['free'], bpm: [rhythm.bpm, rhythm.bpm] } : T.STYLES[style];
      const hats = [...info.hats];
      if (!hats.includes('free')) hats.push('free');
      const foreign = REAL_HATS.filter((h) => !info.hats.includes(h));
      for (let j = 0, picked = 0; picked < 3 && j < foreign.length * 2; j++) {
        const h = foreign[(si * 3 + j * 5) % foreign.length];
        if (!hats.includes(h)) { hats.push(h); picked++; }
      }
      hats.forEach((hat, hi) => {
        const off = (si * 7 + hi * 11) % 72;
        for (let k = 0; k < PER_COMBO; k++) {
          const idx = (off + 5 * k) % 72;   // 72 = 3 bars x 3 rolls x 4 skel x 2 seeds
          const seed = SEEDS[idx & 1], skel = SKELS[(idx >> 1) & 3], rolls = ROLLS[((idx >> 3) % 3)], bars = BARS[Math.floor(idx / 24)];
          const kk = k + hi + si;
          const o = { style, hat, skel, seed, rolls, bars, tight: TIGHTS[kk & 3], swingGrid: kk % 4 === 3 ? 8 : 16, kit: kk % 7 === 6 ? 'B' : 'A' };
          if (kk % 5 === 2) o.swing = 0.5;
          if (kk % 3 === 1 && style !== T.SOURCE) o.bpm = info.bpm[0]; else if (kk % 3 === 2 && style !== T.SOURCE) o.bpm = info.bpm[1];
          if (THUMP_STEP()) {
            o.thump = true;
            const r = T.rng(900 + mi);
            o.snd = LANES.map(() => ({ pitch: Math.round((r() - 0.5) * 24), decay: Math.round((0.3 + r() * 0.7) * 100) / 100, tone: 0, space: 0 }));
            o.laneSet = LANES.map((_, l) => ({ db: Math.round((r() * 18 - 12) * 10) / 10, mute: mi % 17 === 0 && l === 1 }));
          }
          add('pattern-m' + String(++mi).padStart(4, '0'), o, 'matrix');
        }
      });
    });
    if (thumpLeft > 0) throw new Error('pattern: ' + thumpLeft + ' thump cases not placed');

    /* ---------------- special cases ---------------- */
    const std = (o) => ({ style: 'trap', hat: 'straight 8ths', skel: 0, seed: 2, rolls: 0.5, bars: 2, ...o });
    const slug = (s) => s.replace(/[^A-Za-z0-9]+/g, '-').replace(/^-|-$/g, '');
    // every figure at rolls 1, bars 4: three styles x two seeds (drill, roll into snare and bar, tr segments)
    HAT_NAMES.forEach((hat, hi) => {
      for (const style of ['trap', 'drill', 'boom bap']) for (const seed of SEEDS) {
        add('pattern-fig-' + slug(hat) + '-' + slug(style) + '-s' + seed, std({ style, hat, seed, rolls: 1, bars: 4, skel: (hi & 1) ? 0.67 : 0, tight: 1 }), 'fig');
      }
    });
    // forced steps: on and off, sparse and dense, on every lane
    const FSTY = ['boom bap', 'trap', 'drill', 'house', 'dembow'];
    FSTY.forEach((style, i) => {
      for (const seed of SEEDS) for (const [fo, ff] of [[0.15, 0.15], [0.4, 0.05], [0.05, 0.4]]) {
        add('pattern-forced-' + slug(style) + '-s' + seed + '-on' + fo + '-off' + ff, std({ style, hat: T.STYLES[style].hats[0], seed, rolls: 0.5, bars: 2, skel: 0.34, forced: { seed: 40 + i * 3 + seed, on: fo, off: ff } }), 'forced');
      }
    });
    // forced inside a roll and inside a pause, on the percs lane (lane 2), figures with rolls, gaps (n 0) and grid parts
    for (const hat of ['triplet flick', 'stutter 1/64', '8ths, roll into the snare', 'double time', 'gaps and fills', 'half-bar ramp up', 'uk drill flick', 'ny drill rolls', 'uk drill gallop']) {
      for (const seed of [1, 2, 3, 7]) {
        add('pattern-forced-roll-' + slug(hat) + '-s' + seed, std({ style: 'trap', hat, seed, rolls: 1, bars: 4, forced: { seed: 70 + seed, on: 0.3, off: 0.2, lanes: [2] } }), 'forced-roll');
      }
    }
    for (const [hat, sets] of [['stutter 1/64', [[2, 12, 1], [2, 13, 1], [2, 28, 1]]], ['gaps and fills', [[2, 4, 1], [2, 5, 1], [2, 20, 1], [2, 21, 0]]]]) {
      for (const seed of [1, 2, 3, 4, 5, 6, 7, 8]) {
        add('pattern-forced-pause-' + slug(hat) + '-s' + seed, std({ style: 'trap', hat, seed, rolls: 1, bars: 2, skel: 0, forced: { seed: 0, on: 0, off: 0, set: sets } }), 'forced-pause');
        add('pattern-forced-pause-off-' + slug(hat) + '-s' + seed, std({ style: 'trap', hat, seed, rolls: 1, bars: 2, skel: 0, forced: { seed: 0, on: 0, off: 0, set: sets.map(([l, s]) => [l, s, 0]) } }), 'forced-pause');
      }
    }
    for (const hat of ['uk drill flick', 'uk drill gallop', 'ny drill drive', 'ny drill rolls', 'drill tresillo']) {
      for (const seed of SEEDS) add('pattern-forced-grid-' + slug(hat) + '-s' + seed, std({ style: 'drill', hat, seed, rolls: 0.5, bars: 4, forced: { seed: 90 + seed, on: 0.2, off: 0.2, lanes: [2] } }), 'forced-grid');
    }
    // forced on a style whose tables differ, with the SOURCE style (the recorded rhythm)
    for (const seed of SEEDS) add('pattern-forced-source-s' + seed, std({ style: T.SOURCE, hat: 'free', seed, rolls: 0, bars: 2, forced: { seed: 95 + seed, on: 0.2, off: 0.2 } }), 'forced');
    // tight 0.5 and 0 with swing on 8ths (and 16ths), swing 0 to 1
    for (const tight of [0.5, 0, 1, undefined]) for (const swing of [0, 0.32, 0.66, 1]) for (const grid of [8, 16]) {
      const tag = (tight === undefined ? 'none' : tight) + '-sw' + swing + '-g' + grid;
      add('pattern-swing-' + tag, std({ style: 'boom bap', hat: 'straight 16ths', seed: 7, rolls: 0, bars: 2, skel: 0.34, tight, swing, swingGrid: grid }), 'swing');
    }
    for (const tight of [0.5, 0]) for (const hat of ['uk drill flick', 'triplet run']) {
      add('pattern-swing-' + slug(hat) + '-t' + tight, std({ style: 'drill', hat, seed: 2, rolls: 1, bars: 2, tight, swing: 0.5, swingGrid: 8 }), 'swing');
    }
    // push and busy 0, 1, 2
    for (const push of [0, 1, 2]) for (const busy of [0, 1, 2]) {
      add('pattern-push' + push + '-busy' + busy, std({ style: 'trap', hat: '16ths, roll into the snare', seed: 2, rolls: 1, bars: 2, push, busy: [busy, busy, busy, busy, busy] }), 'push');
    }
    for (const push of [0, 1, 2]) for (let l = 0; l < 5; l++) {
      const busy = [1, 1, 1, 1, 1]; busy[l] = push === 0 ? 2 : 0;
      add('pattern-busylane' + l + '-push' + push, std({ style: 'house', hat: 'offbeat open', seed: 7, rolls: 0.5, bars: 2, push, busy }), 'push');
    }
    // tape at amt 1: rev, rat, pitch 12 (each alone and together)
    for (const [name, tape] of [['rev', { rev: 1, rat: 0, pitch: 0 }], ['rat', { rev: 0, rat: 1, pitch: 0 }], ['pitch', { rev: 0, rat: 0, pitch: 12 }], ['all', { rev: 1, rat: 1, pitch: 12 }], ['mid', { rev: 0.5, rat: 0.5, pitch: 7 }]]) {
      for (const seed of SEEDS) {
        add('pattern-tape-' + name + '-s' + seed, std({ style: 'boom bap', hat: 'straight 16ths', seed, rolls: 0.5, bars: 2, skel: 0.34, tape: { amt: 1, lanes: [true, true, true, true, true], ...tape } }), 'tape');
      }
    }
    // empty pools: all lanes, one lane, only the kick lane; no slice in any hit then
    for (const kit of ['none', 'noPercs', 'onlyKick']) for (const seed of SEEDS) {
      add('pattern-pools-' + kit + '-s' + seed, std({ style: 'trap', hat: 'triplet flick', seed, rolls: 1, bars: 2, kit }), 'pools');
    }
    add('pattern-pools-kitB-s2', std({ style: 'trap', hat: 'triplet flick', seed: 2, rolls: 1, bars: 2, kit: 'B' }), 'pools');
    // tapeOn per lane: none, all, one at a time, pairs; amt 0.6 and 1
    const tapeSets = [[0, 0, 0, 0, 0], [1, 1, 1, 1, 1], [1, 0, 0, 0, 0], [0, 1, 0, 0, 0], [0, 0, 1, 0, 0], [0, 0, 0, 1, 0], [0, 0, 0, 0, 1], [1, 0, 1, 0, 1], [0, 1, 0, 1, 0]];
    tapeSets.forEach((ts, i) => {
      for (const amt of [0.6, 1]) add('pattern-tapelanes-' + ts.join('') + '-a' + amt, std({ style: 'modern', hat: T.STYLES.modern.hats[0], seed: 2 + 5 * (i & 1), rolls: 0.5, bars: 2, tape: { amt, rev: 0.4, rat: 0.5, pitch: 5, lanes: ts.map(Boolean) } }), 'tapelanes');
    });
    // the SOURCE style on its own, with a few figures and tight
    for (const hat of ['free', 'straight 8ths', 'triplet flick']) for (const seed of SEEDS) {
      add('pattern-source-' + slug(hat) + '-s' + seed, std({ style: T.SOURCE, hat, seed, rolls: 1, bars: 4, tight: 0.5 }), 'source');
    }

    /* ---------------- batches ---------------- */
    const batches = [];
    let cur = [], size = 0;
    for (const r of records) {
      const n = JSON.stringify(r.rec).length;
      if (cur.length && size + n > BATCH_BYTES) { batches.push(cur); cur = []; size = 0; }
      cur.push(r); size += n;
    }
    if (cur.length) batches.push(cur);
    batches.forEach((b, bi) => {
      const name = ctx.writeJson('pattern.b' + String(bi + 1).padStart(2, '0') + '.json', { version: 1, cases: b.map((r) => r.rec) });
      b.forEach((r, i) => {
        const files = { batch: name, slicesFrom: slicesFile, data: dataFile };
        if (r.isSource) files.rhythm = rhythmFile;
        ctx.addCase({ id: r.id, params: { ...r.params, index: i }, files });
      });
    });
  },
};
