# kind analysis

Stage `ref/stages/analysis.mjs`. Source analysis: onsets, slices, features. The input of each case is in `files.input`
(signal `src.<name>.<sr>.f32`, described in `docs/sources.md`).

Sources: kitchen 48000, junk drawer 48000, kitchen 44100, impulses 48000, tempo100 48000. sens: 0.3, 0.55, 0.8.

## Cases `analysis-<name>-<sr>-s<sens>` (15 cases)

For example `analysis-kitchen-48000-s0.55`, `analysis-junk-drawer-48000-s0.3`.
- `params`: `{ source, sr, sens, length }`.
- `files.input`: the signal. `files.result`: `analysis.<name>-<sr>-s<sens>.json`. `files.data`: `analysis.<name>-<sr>-s<sens>.data.f32`.
- `result` JSON: `{ onsets, nf, slices }`.
  - `onsets`: array of integers, the result of `detectOnsets(x, sr, sens)` (`dsp.js:62`), before rejection in `analyze`. Exact.
  - `nf`: `percentile(blockEnv(x, 5 * ms), 0.2)`, `ms = round(sr / 1000)` (`dsp.js:286`), the noise level. A number.
  - `slices`: the result of `T.analyze(x, sr, sens)` (`dsp.js:284`), with these fields per slice:
    `id`, `start`, `end` (samples, integers, exact), `strength` (envelope peak, float32 as a number), `pre` (peak before the onset / strength),
    `auto` (class, string, exact), `cls` (null), `off` (false), `fav` (false), `feat` (in full, fields below),
    `dataOffset`, `dataLength` (position of the slice data in `files.data`, in samples).
  - `feat` (`features`, `dsp.js:218`): `lowR`, `centroid`, `flat`, `conf`, `f0`, `attack`, `rise`, `decay`, `dur`, `low` (9 numbers,
    `lowBands`), `nb` (5 numbers), `fresh`, `lowNew`. A `null` value in the JSON is a JS non-finite number.
  - `rev` (the mirror of the slice data) is not written: it is `data` in reverse order.
- `data`: float32 LE, the data of all slices one after another (`slice.data`, peak 0.85, after fade-in/out). Slice `i` occupies
  `[dataOffset, dataOffset + dataLength)`.

Tolerances: onsets, `start`, `end`, `auto`, `id` exact; `feat` features rel 1e-9; slice data 1e-6.

## Cases `analysis-bands-<name>-<sr>` (5 cases)

One for each source in the list above, at sens 0.55 (the stage has 15 + 5 + 1 = 21 cases in total).
- `params`: `{ source, sr, sens: 0.55, slices: [a, b] }`: `a` is the first slice, `b` is the slice with index `n >> 1`.
- `files`: `input` (the signal), `data` and `slicesFrom` (files of the case `analysis-<name>-<sr>-s0.55`: the data and the slices),
  `result`: `analysis.bands.<name>.<sr>.json`: `{ lowBands, newBands }`.
  - `lowBands`: `[ { slice, sr, out } ]`: `out` is the 9 numbers of `lowBands(slice.data, sr)` (`dsp.js:153`).
  - `newBands`: `[ { slice, s, n, sr, out } ]`: `out = newBands(x, s, n, sr)` (`dsp.js:203`) = `{ nb: 5 numbers, fresh, lowNew }`,
    `x` is the whole signal `files.input`, `s` is the slice start, `n = max(20 ms, min(60 ms, lim - s))` as in `analyze`. The last entry
    has `slice: null`, `s: 0`, `n: 20 ms`: an edge without a "before" window (`pre = null`).
- Tolerances as for `feat`: rel 1e-9.

## Case `analysis-env`

- `params`: `{ source: 'kitchen', sr: 48000, bs: 240, qs: [0, 0.05, 0.2, 0.5, 0.95, 1] }`.
- `files.input`: the signal; `files.env`: `analysis.env.f32`, `blockEnv(x, bs)` (`dsp.js:138`), float32, `ceil(length / bs)` values;
  `files.percentile`: `analysis.percentile.json`: `{ bs, length, percentile: [ { q, value } ] }`, `value = percentile(env, q)` (`dsp.js:133`).
  The last entry `{ q: 0.2, value: -120, note: 'empty input' }` is `percentile([], 0.2)`.
- Tolerances: `env` exact after float32; `percentile` exact (element selection, no arithmetic).

The lock hashes only the `.json` files of this stage.
