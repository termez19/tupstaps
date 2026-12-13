// tables: every table and constant of dsp.js in one JSON. See ref/docs/tables.md.
// JSON.stringify drops functions silently, so the stage checks that no table holds one.
export default {
  kind: 'tables',
  run(ctx) {
    const T = ctx.T, I = T.__int;
    const t = {
      LANES: T.LANES, HUE: T.HUE, HINT: T.HINT, BLURB: T.BLURB, GENRES: T.GENRES, STYLES: T.STYLES, HATS: T.HATS,
      SOURCE: T.SOURCE, NEUTRAL: T.NEUTRAL, SNAPS: T.SNAPS, LOOSE_MS: T.LOOSE_MS, MAXSTEPS: T.MAXSTEPS, RK: T.RK, DEMOS: T.DEMOS,
      ACC: I.ACC, LEN: I.LEN, GM: I.GM, LOWF: I.LOWF, BAND: I.BAND, NOTE_NAMES: I.NOTE_NAMES,
      LOWB: I.LOWB, GROW: I.GROW, PERC: I.PERC, KIT_HINT: I.KIT_HINT, SOURCE_CURVES: I.SOURCE_CURVES,
      // key order of the objects (JSON keeps it, listed explicitly because the pick of a style by index depends on it)
      STYLE_NAMES: Object.keys(T.STYLES), HAT_NAMES: Object.keys(T.HATS), DEMO_NAMES: Object.keys(T.DEMOS),
    };
    const walk = (v, p) => {
      if (typeof v === 'function' || v === undefined) throw new Error('tables: function or undefined at ' + p);
      if (typeof v === 'number' && !Number.isFinite(v)) throw new Error('tables: non-finite number at ' + p);
      if (v && typeof v === 'object') for (const [k, c] of Object.entries(v)) walk(c, p + '.' + k);
    };
    walk(t, 'tables');
    const counts = { styles: t.STYLE_NAMES.length, hats: t.HAT_NAMES.length, genres: t.GENRES.length, lanes: t.LANES.length };
    ctx.addCase({ id: 'tables', params: { counts }, files: { tables: ctx.writeJson('tables.json', t) } });
  },
};
