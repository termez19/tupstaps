# kind grid

Stage `ref/stages/grid.mjs`. Small pure functions of the prototype: curves, swing, hit time, snapping, weight and probability,
style tables, the default state, random arrays. 10 cases. Field names are as in JS. Numbers: rel 1e-12,
discrete values (strings, integers, flags, structure) exact. The lock hashes `.json` and `.f64`.

General: `STYLE_NAMES = Object.keys(STYLES)` (17 names, order as in `dsp.js:338`), `SOURCE = 'the source itself'` (`dsp.js:527`).
The file `grid.rhythm.json` (input): `{ from: { source: 'kitchen', sr: 48000, sens: 0.55 }, rhythm: { bpm, fit, base } }`, the real result of
`sourceRhythm` (`dsp.js:533`) for recording the rhythm of a source. The test passes it as `rhythm` to `styleInfo`/`styleTables`/`styleCurves`.

## grid-evalcurve (`evalCurve`, `dsp.js:591`)
- `files.input`: `grid.evalcurve.json`: `{ xs, rhythm, curves }`. `xs`: 257 points `i / 256` (i = 0..256) and four outside the range:
  -0.5, -1e-9, 1 + 1e-9, 1.5 (261 in total). `curves`: `[ { name, style, withRhythm, curve, pts, offset, length } ]`:
  `pts` is `[ { x, y } ]` (this is how `styleCurves` stores them, `dsp.js:576`), `style` and `curve` (`density`, `offbeat`, `repeat`) = where the points came from
  (`null` for the edge-case curves). Curves: 32 styles with 3 each, SOURCE without rhythm and with rhythm with 3 each, six edge cases (one point, two points,
  a repeated x in the middle and at the start, steep ones, not starting from 0): 108 in total.
- `files.result`: `grid.evalcurve.y.f64`: the values `evalCurve(pts, xs[j])` one after another; curve `c` occupies `[c.offset, c.offset + c.length)`,
  `length` is 261 for all.

## grid-swingpos (`swingPos`, `dsp.js:613`)
- `params`: `swings` [0, 0.18, 0.32, 0.6, 1], `grids` [8, 16], p = 0..63 (integers). `files.result`: `grid.swingpos.f64`, 640 numbers,
  order: swing, grid, p (p is the fastest).

## grid-hittime (`hitTime`, `dsp.js:619`)
- `hitTime(s, S, sd, hum)`, `S = { swing, swingGrid, tight }`, `sd = 60 / bpm / 4`. Order of the nested loops (outer first):
  bpm [92, 140], swing, grid, tight [1, 0.5, 0, `null`], hum [0, 0.25, 0.5, 1], s 0..63. `tight: null` means the `tight` field is absent
  from `S` (`tightOf` gives 1, `dsp.js:618`). `files.result`: `grid.hittime.f64`, 20480 numbers. The result is limited from below by zero (`max(0, ...)`).

## grid-snap (`snapUnit`, `snapX`, `dsp.js:624`)
- `files.result`: `grid.snap.json`: `{ xs, snapUnit, snapX }`. `xs`: 65 points `i / 64` and 11 special ones (0.013, 1/3, 0.999, -0.1, 1.2 and points
  where `x / u` is exactly k + 0.5: a check of JS rounding up).
  `snapUnit`: `[ { bars, mode, u } ]`, `snapX`: `[ { bars, mode, out } ]`, `out[j] = snapX(xs[j], bars, mode)`.
  bars: 1, 2, 3, 4, 8; mode: `off`, `bar`, `beat`, `16th` (`SNAPS`). `-0` is written as `0` in JSON.

## grid-weight and grid-prob (`weight` `dsp.js:600`, `prob` `dsp.js:604`)
- `grid-weight`: `weight(styleTables(style), l, p, o)`, order: style (`STYLE_NAMES`), lane 0..4, p 0..15, o [0, 0.25, 0.5, 1]. `files.result`:
  `grid.weight.f64`, 5440 numbers.
- `grid-prob`: `prob(w, d)`, w = i / 20 (i 0..20), d = j / 20 (j 0..40), order w, d. `grid.prob.f64`, 861 numbers (includes d > 1: the clip and the contribution of `max(0, d - 0.75)`).

## grid-styleinfo (`styleInfo`, `styleTables`, `styleCurves`, `dsp.js:571-578`)
- `files.input`: `grid.rhythm.json`. `files.result`: `grid.styleinfo.json`: an array of 68 entries
  `{ name, withRhythm, styleInfo, styleTables, styleCurves }`: names = 32 styles, SOURCE, `'no such style'` (gives `STYLES.loose`), each without rhythm
  and with rhythm (`withRhythm`). Only SOURCE reacts to the rhythm (genre `free`, `bpm: [rhythm.bpm, rhythm.bpm]`, base from the rhythm);
  SOURCE without rhythm returns `STYLES.loose`. `styleTables`: 5 arrays of 16 (LANES order). `styleCurves`: `{ density, offbeat, repeat }`, points `{ x, y }`.
  `styleInfo.curves` stay as `[x, y]` pairs as in `dsp.js`.

## grid-defaultstate (`defaultState`, `dsp.js:631`)
- `files.result`: `grid.defaultstate.json`, the whole state S. `forced` is 5 arrays of 64 `null`; `kit` is 5 empty arrays;
  `curves` = `styleCurves('boom bap')`. Everything exact, numbers rel 1e-12.

## grid-randall-2 and grid-randall-7 (`randAll`, `dsp.js:589`)
- `params`: `{ seed, lanes: 5, keys: RK, steps: 64, order }`. `files.result`: `grid.randall.<seed>.f64`, 2880 float64 numbers,
  order: lane, key from `RK` (`hit, rep, var, rev, rat, pit, hum, acc, rol`), step 0..63. The numbers are `uint32 / 2^32`, the comparison is exact.
