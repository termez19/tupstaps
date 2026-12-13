// grid: the small pure functions of the prototype: curves, swing, hit time, snap, weight, prob, style tables, default state,
// the random arrays of randAll. See ref/docs/grid.md.
const RHYTHM_FROM = ['kitchen', 48000, 0.55];   // a real sourceRhythm result is used as the "recorded rhythm" of the SOURCE style

export default {
  kind: 'grid',
  run(ctx) {
    const T = ctx.T, I = T.__int;
    const STYLE_NAMES = Object.keys(T.STYLES);
    const NAMES = [...STYLE_NAMES, T.SOURCE, 'no such style'];

    // the recorded rhythm: real result of sourceRhythm on a source; if that is null, a synthetic one from the loose tables
    const [rn, rsr, rsens] = RHYTHM_FROM;
    const rhythm = T.sourceRhythm(T.analyze(ctx.source(rn, rsr).x, rsr, rsens), rsr);
    if (!rhythm) throw new Error('grid: sourceRhythm gave null for ' + RHYTHM_FROM.join(' '));
    const rhythmFile = ctx.writeJson('grid.rhythm.json', { from: { source: rn, sr: rsr, sens: rsens }, rhythm });

    // ---- evalCurve: every curve of every style (as styleCurves gives it) plus hand-made edge curves, x = i/256 and a few outside
    {
      const xs = [];
      for (let i = 0; i <= 256; i++) xs.push(i / 256);
      xs.push(-0.5, -1e-9, 1 + 1e-9, 1.5);
      const curves = [];
      for (const style of [...STYLE_NAMES, T.SOURCE]) {
        for (const withRhythm of style === T.SOURCE ? [false, true] : [false]) {
          const c = T.styleCurves(style, withRhythm ? rhythm : undefined);
          for (const k of ['density', 'offbeat', 'repeat']) curves.push({ name: style + (withRhythm ? ' (rhythm)' : '') + ' / ' + k, style, withRhythm, curve: k, pts: c[k] });
        }
      }
      const P = (a) => a.map(([x, y]) => ({ x, y }));
      const edge = {
        'one point': P([[0.5, 0.3]]),
        'two points': P([[0, 0.1], [1, 0.9]]),
        'same x twice': P([[0, 0], [0.5, 1], [0.5, 0.2], [1, 1]]),
        'same x first': P([[0.25, 0.4], [0.25, 0.9], [1, 0.1]]),
        'steep': P([[0, 0], [0.001, 1], [0.999, 1], [1, 0]]),
        'not from zero': P([[0.2, 0.5], [0.6, 0.1], [0.8, 0.8]]),
      };
      for (const [name, pts] of Object.entries(edge)) curves.push({ name: 'edge: ' + name, style: null, withRhythm: false, curve: null, pts });
      const y = [];
      for (const c of curves) { c.offset = y.length; for (const x of xs) y.push(T.evalCurve(c.pts, x)); c.length = xs.length; }
      ctx.addCase({
        id: 'grid-evalcurve', params: { curves: curves.length, xs: xs.length, step: '1/256' },
        files: { input: ctx.writeJson('grid.evalcurve.json', { xs, rhythm: rhythmFile, curves }), result: ctx.writeF64('grid.evalcurve.y.f64', y) },
      });
    }

    // ---- swingPos: p 0..63, swing x grid
    const SWINGS = [0, 0.18, 0.32, 0.6, 1], GRIDS = [8, 16], PS = Array.from({ length: 64 }, (_, i) => i);
    {
      const y = [];
      for (const sw of SWINGS) for (const g of GRIDS) for (const p of PS) y.push(T.swingPos(p, sw, g));
      ctx.addCase({
        id: 'grid-swingpos', params: { swings: SWINGS, grids: GRIDS, p: '0..63', order: 'swing, grid, p' },
        files: { result: ctx.writeF64('grid.swingpos.f64', y) },
      });
    }

    // ---- hitTime(s, S, sd, hum): s 0..63, S = { swing, swingGrid, tight }, tight null = the field is absent (tightOf gives 1)
    {
      const TIGHTS = [1, 0.5, 0, null], HUMS = [0, 0.25, 0.5, 1], BPMS = [92, 140], y = [];
      for (const bpm of BPMS) for (const sw of SWINGS) for (const g of GRIDS) for (const t of TIGHTS) for (const hum of HUMS) for (const s of PS) {
        const S = { swing: sw, swingGrid: g };
        if (t !== null) S.tight = t;
        y.push(T.hitTime(s, S, 60 / bpm / 4, hum));
      }
      ctx.addCase({
        id: 'grid-hittime', params: { bpms: BPMS, swings: SWINGS, grids: GRIDS, tights: TIGHTS, hums: HUMS, s: '0..63', sd: '60 / bpm / 4', order: 'bpm, swing, grid, tight, hum, s' },
        files: { result: ctx.writeF64('grid.hittime.f64', y) },
      });
    }

    // ---- snapUnit, snapX
    {
      const BARS = [1, 2, 3, 4, 8];
      const xs = [];
      for (let i = 0; i <= 64; i++) xs.push(i / 64);
      xs.push(0.013, 1 / 3, 0.999, -0.1, 1.2, 0.5 / 16, 1.5 / 16, 2.5 / 16, 0.5 / 64, 0.5 / 4, 0.5 / 8);
      const unit = [], snap = [];
      for (const bars of BARS) for (const mode of T.SNAPS) {
        unit.push({ bars, mode, u: T.snapUnit(bars, mode) });
        snap.push({ bars, mode, out: xs.map((x) => T.snapX(x, bars, mode)) });
      }
      ctx.addCase({
        id: 'grid-snap', params: { bars: BARS, modes: T.SNAPS, xs: xs.length },
        files: { result: ctx.writeJson('grid.snap.json', { xs, snapUnit: unit, snapX: snap }) },
      });
    }

    // ---- weight(tb, l, p, o) on the tables of every style; prob(w, d)
    {
      const OS = [0, 0.25, 0.5, 1], y = [];
      for (const style of STYLE_NAMES) {
        const tb = T.styleTables(style);
        for (let l = 0; l < 5; l++) for (let p = 0; p < 16; p++) for (const o of OS) y.push(T.weight(tb, l, p, o));
      }
      ctx.addCase({
        id: 'grid-weight', params: { styles: STYLE_NAMES, os: OS, order: 'style (STYLE_NAMES), lane 0..4, p 0..15, o' },
        files: { result: ctx.writeF64('grid.weight.f64', y) },
      });
      const WS = [], DS = [], py = [];
      for (let i = 0; i <= 20; i++) WS.push(i / 20);
      for (let i = 0; i <= 40; i++) DS.push(i / 20);
      for (const w of WS) for (const d of DS) py.push(I.prob(w, d));
      ctx.addCase({
        id: 'grid-prob', params: { ws: WS, ds: DS, order: 'w, d' },
        files: { result: ctx.writeF64('grid.prob.f64', py) },
      });
    }

    // ---- styleInfo, styleTables, styleCurves: every style name, the SOURCE name and an unknown name, without and with a rhythm
    {
      const rows = [];
      for (const name of NAMES) for (const withRhythm of [false, true]) {
        const r = withRhythm ? rhythm : undefined;
        rows.push({ name, withRhythm, styleInfo: T.styleInfo(name, r), styleTables: T.styleTables(name, r), styleCurves: T.styleCurves(name, r) });
      }
      ctx.addCase({
        id: 'grid-styleinfo', params: { names: NAMES, rhythm: 'grid.rhythm.json' },
        files: { input: rhythmFile, result: ctx.writeJson('grid.styleinfo.json', rows) },
      });
    }

    // ---- defaultState, randAll(2), randAll(7)
    ctx.addCase({ id: 'grid-defaultstate', params: {}, files: { result: ctx.writeJson('grid.defaultstate.json', T.defaultState()) } });
    for (const seed of [2, 7]) {
      const R = T.randAll(seed), y = [];
      for (const lane of R) for (const k of T.RK) for (let s = 0; s < T.MAXSTEPS; s++) y.push(lane[k][s]);
      ctx.addCase({
        id: 'grid-randall-' + seed, params: { seed, lanes: 5, keys: T.RK, steps: T.MAXSTEPS, order: 'lane, key (RK), step' },
        files: { result: ctx.writeF64('grid.randall.' + seed + '.f64', y) },
      });
    }
  },
};
