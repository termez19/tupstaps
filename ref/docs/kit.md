# kind kit and sounddice

Stage `ref/stages/kit.mjs` writes two kinds: `kit` (15 cases) and `sounddice` (6 cases).

## kind kit: cases `kit-<name>-<sr>-s<sens>` (15 cases)
The sources and sens are the same as in the analysis stage (`analysis-<name>-<sr>-s<sens>`; the id of the analysis case is in `params.analysis`).
- `params`: `{ source, sr, sens, slices, analysis, seeds: [1..5], kitSizes: [3, 5, 8], variants }`. `variants`: a description of the four variants
  (below), the ids are already chosen.
- `files.slices`: `kit.<name>.slices.json`: an array of slices (input): `{ id, start, end, strength, pre, auto, cls, off, fav, feat }`, `feat` in full
  (`lowR, centroid, flat, conf, f0, attack, rise, decay, dur, low, nb, fresh, lowNew`). Without the `data` and `rev` data: `scoreSlices`, `pickKit` and `pools` do not
  read them; if needed, the data is in `files.data` of the analysis case. `id` equals the index in the array (`pickKit` takes `slices[id]`).
  The input has `cls: null`, `off: false`, `fav: false`; the variants change `fav` and `off` (described below).
- `files.result`: `kit.<name>.json`: `{ score, picks }`.
  - `score`: `[ { id, fv, score } ]`, `scoreSlices(slices)` (`dsp.js:650`) on the input slices: `fv` is 5 numbers, `score` is a number. rel 1e-9.
  - `picks`: `[ { seed, kitSize, variant, kit, pools } ]`, loop order: seed 1..5, kitSize 3/5/8, variant. `pickKit(slices, { kitSize }, rng(seed), keep)`
    (`dsp.js:671`), `kit` is its result: 5 arrays of ids in the order of selection (exact). `pools` is `pools(slices, { kit })` (`dsp.js:699`),
    with slices replaced by their `id` (exact). Every call starts with a fresh `rng(seed)` and fresh copies of the slices.
- Variants (`variant`), ids in `params.variants`:
  - `plain`: no `keep`, no `fav`, no `off`.
  - `keep0`: `keep = [ ids, null, null, null, null ]`, `ids` are the first two slices of class tups (`[0]` if there are none); lane 0 is returned as is.
  - `fav2`: slices with ids `fav` (the first enabled slices of the first two classes that have them) get `fav = true`.
  - `off1`: the slice with index `n >> 1` gets `off = true`.
- In `kit` and `pools` an empty array means the lane has no candidates (this happens for tones and texture on these sources).

## kind sounddice: cases `sounddice-a<amt>-<mask>` (6 cases)
`amt` 0.5, 0.6, 0.8; `mask`: `free` (no locks, `lanes` is not passed) and `lock1` (lock on lane 1: `lanes = [null, { pitch: 3, decay: 0.55, tone: -0.2, space: 0.35 }, null, null, null]`).
- `params`: `{ amt, mask, seeds: [1..8] }`. `files.input`: `snd.<amt>.<mask>.input.json`: `{ amt, lanes, seeds }`.
- `files.result`: `snd.<amt>.<mask>.json`: an array of 8 elements (seed 1..8), each is 5 objects `{ pitch, decay, tone, space }`,
  the result of `soundDice(rng(seed), amt, lanes)` (`dsp.js:948`). Exact (the values are already rounded to hundredths where the prototype does so, compare `decay` with rel 1e-9).
  The locked lane 1 is returned as a copy of the lock and does not consume RNG numbers: the numbers of the following lanes are shifted, and this is checked.

Tolerances: `scoreSlices` rel 1e-9; `pickKit`, `pools`, `soundDice` exact. The lock hashes `.json` (slices, results, inputs).
