// kit and sounddice: scoreSlices, pickKit and pools on the slices of the analysis cases; soundDice on seeds and masks.
// See ref/docs/kit.md.
import { ANALYSIS_SOURCES, ANALYSIS_SENS, analyzeCached } from '../lib/slicecache.mjs';
import { slug } from '../lib/synth.mjs';

const SEEDS = [1, 2, 3, 4, 5], SIZES = [3, 5, 8], VARIANTS = ['plain', 'keep0', 'fav2', 'off1'];
const DICE_SEEDS = [1, 2, 3, 4, 5, 6, 7, 8], DICE_AMT = [0.5, 0.6, 0.8];
const LOCK1 = { pitch: 3, decay: 0.55, tone: -0.2, space: 0.35 };

// slice metadata as written to the input file (no audio data, no rev: the kit code does not read them)
const meta = (s) => ({ id: s.id, start: s.start, end: s.end, strength: s.strength, pre: s.pre, auto: s.auto, cls: s.cls, off: s.off, fav: s.fav, feat: s.feat });
const classOf = (s) => s.cls || s.auto;

export default {
  kind: ['kit', 'sounddice'],
  run(ctx) {
    const T = ctx.T;
    for (const [name, sr] of ANALYSIS_SOURCES) for (const sens of ANALYSIS_SENS) {
      const tag = slug(name) + '-' + sr + '-s' + sens;
      const base = analyzeCached(ctx, name, sr, sens);
      const fresh = () => base.map((s) => ({ ...s }));   // pickKit and scoreSlices write fv and score: work on copies
      const metaList = base.map(meta);
      const n = base.length;

      // scoreSlices on the plain slices
      const sc = fresh();
      T.scoreSlices(sc);
      const score = sc.map((s) => ({ id: s.id, fv: s.fv, score: s.score }));

      // variants: ids chosen from the slices (deterministic): keep = the first two slices of the tups class (or slice 0),
      // fav = the first non-off slice of each of the first two classes that have one, off = the middle slice
      const firstTups = base.filter((s) => classOf(s) === 'tups').slice(0, 2).map((s) => s.id);
      const keepIds = firstTups.length ? firstTups : [0];
      const favIds = [];
      for (const lane of T.LANES) { const s = base.find((q) => classOf(q) === lane && !q.off); if (s && favIds.length < 2) favIds.push(s.id); }
      const offId = n >> 1;
      const variants = {
        plain: { keep: null, fav: [], off: null },
        keep0: { keep: [keepIds, null, null, null, null], fav: [], off: null },
        fav2: { keep: null, fav: favIds, off: null },
        off1: { keep: null, fav: [], off: offId },
      };

      const picks = [];
      for (const seed of SEEDS) for (const kitSize of SIZES) for (const v of VARIANTS) {
        const sl = fresh(), spec = variants[v];
        for (const id of spec.fav) sl[id].fav = true;
        if (spec.off !== null) sl[spec.off].off = true;
        const S = { kitSize };
        const kit = T.pickKit(sl, S, T.rng(seed), spec.keep || undefined);
        S.kit = kit;
        const pools = T.pools(sl, S).map((pl) => pl.map((s) => s.id));
        picks.push({ seed, kitSize, variant: v, kit, pools });
      }
      ctx.addCase({
        id: 'kit-' + tag, kind: 'kit',
        params: { source: name, sr, sens, slices: n, analysis: 'analysis-' + tag, seeds: SEEDS, kitSizes: SIZES, variants },
        files: {
          slices: ctx.writeJson('kit.' + tag + '.slices.json', metaList),
          result: ctx.writeJson('kit.' + tag + '.json', { score, picks }),
        },
      });
    }

    // sound dice: seeds 1..8, amt, mask without locks and with lane 1 locked
    const MASKS = { free: null, lock1: [null, LOCK1, null, null, null] };
    for (const amt of DICE_AMT) for (const [mask, lanes] of Object.entries(MASKS)) {
      const id = 'sounddice-a' + amt + '-' + mask;
      const res = DICE_SEEDS.map((seed) => T.soundDice(T.rng(seed), amt, lanes || undefined));
      ctx.addCase({
        id, kind: 'sounddice', params: { amt, mask, seeds: DICE_SEEDS },
        files: { input: ctx.writeJson('snd.' + amt + '.' + mask + '.input.json', { amt, lanes, seeds: DICE_SEEDS }), result: ctx.writeJson('snd.' + amt + '.' + mask + '.json', res) },
      });
    }
  },
};
