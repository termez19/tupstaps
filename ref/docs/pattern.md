# kind pattern

Stage `ref/stages/pattern.mjs`. `buildPattern(S, R, pools, tb)` (`dsp.js:714`) on recorded inputs, plus `thump` (`dsp.js:828`) for 200 cases.
2647 cases, id `pattern-<group>-...`. Each case is one element of an array in a batch file; the manifest stores the batch name and the index.

## Case files (`files`)
- `batch`: `pattern.bNN.json` (NN = 01..04, each up to 5 MB): `{ version: 1, cases: [ record, ... ] }`. The case record is at `cases[params.index]`,
  the record has an `id` field (equal to the manifest case id, check it when reading).
- `slicesFrom` + `data`: `pattern.slices.json` and `pattern.slices.data.f32`. The same slices as in the case `analysis-kitchen-48000-s0.55`
  (source kitchen, 48000, sens 0.55), in the `analysis` result format: `{ source, sr, sens, slices: [ { id, start, end, strength, pre, auto, cls, off, fav, feat, dataOffset, dataLength } ] }`;
  the data one after another in the `.f32`. `rev` is not written (the mirror of the data). The loader `tests/support/fixtures.*` (`loadSlices`) reads this pair as it is.
  The slices in the case are needed for `thump` (it reads `feat.low`, `feat.dur`, `feat.lowNew`, does not read `data`) and for checking ids in pools.
- `rhythm` (only for cases with the SOURCE style, that is `params.style = 'the source itself'`): `pattern.rhythm.json`: `{ from, rhythm: { bpm, fit, base } }`,
  the real result of `sourceRhythm` (`dsp.js:533`). It goes into `styleInfo/styleTables/styleCurves(name, rhythm)`.

## Case record (an element of `cases`)
- `id`, `style` (style name), `seed`, `rhythm` (true: the SOURCE style, take the rhythm from `files.rhythm`).
- `S`: the whole state, `defaultState()` (`dsp.js:631`) with the changes of the case. All fields as in JS: `bpm, bars, swing, swingGrid, tight, sens, push, style, skel, hat, rolls,
  tempoLock, kitSize, kit, snd, tape, dirt, lanes, curves, forced`. `forced`: 5 arrays of 64 (`null` | 0 | 1). `curves`: `{ density, offbeat, repeat }`, arrays of `{ x, y }` (what
  `styleCurves(style, rhythm)` gives). In the cases `pattern-swing-none-*` the `tight` field is absent (`tightOf` gives 1).
- `seed`: R = `randAll(seed)` (`dsp.js:589`), seeds 1..8 (2 and 7 in the matrix). The R arrays themselves are not written (they are checked by the grid stage and the RNG test).
- `pools`: 5 lists of slice ids (`pools(slices, S)`, `dsp.js:699`, the result with ids instead of slices). By default kit A: `pickKit` with seed 1 and `kitSize` 8 on the slices of kitchen 48000 / 0.55;
  kit B: seed 3, `kitSize` 3; empty pools are described below. `S.kit` in the record matches the kit of the pools.
- `out`: the result of `buildPattern(S, R, pools, tb)`, where `tb = styleTables(S.style, rhythm)`:
  `{ steps, sd, dur, lanes: [ { on, rep, hits } x 5 ] }`.
  - `on`, `rep`: 0/1 arrays of length `steps` (as `buildPattern` returns them: after roll edits, `on` of a step covered by a roll can be true or false by the rules of `dsp.js:762-782`).
  - `hits`: arrays in the order of `lane.hits` (after sorting, if there were rolls), fields by number:
    `[0] s, [1] t, [2] rep (0/1), [3] forced (0/1), [4] slice id or null, [5] gain, [6] rev (0/1), [7] rat (1..3), [8] rate, [9] semis, [10] roll, [11] of, [12] sub`.
    If roll, of, sub are absent in JS, 0 is written. The roll values start at 1.
- `thump` (only in the 200 cases with `params.thump = true`): per lane, lists of `T.thump(hit, lane, S)` in the order of `hits`. In these cases `S.snd` (pitch, decay), `S.lanes[l].db` and `mute` (in every 17th case of the matrix lane 1 is muted)
  differ, to check different branches. They do not affect the shape of the pattern.

## Tolerances
Discrete values exact: `steps`, `on`, `rep`, `s`, `forced`, slice id, `rev`, `rat`, `semis`, `roll`, `of`, `sub`. `t`, `gain`, `rate`, `sd`, `dur`, `thump` rel 1e-12 (in JS these are the same doubles).

## Case groups (`params.group`)
- `matrix` (2304): a deterministic selection. 17 styles and SOURCE; for each style all its hat figures, `free` and three foreign ones (129 style-figure pairs), 18 cases per pair out of 72 combinations
  skel (0, 0.34, 0.67, 0.99) x seed (2, 7) x rolls (0, 0.5, 1) x bars (1, 2, 4), with step 5 around the cycle, shifted per pair. Additionally in a cycle: tight 1, 1, 0.5, 0; `swingGrid` 8 for every fourth; swing 0.5
  for every fifth (otherwise the style swing); `bpm` the middle, the lower or the upper bound of the style range (SOURCE: the bpm of the rhythm); kit B for every seventh. 200 of them with `thump`.
  The tempo, swing and style curves are set in `S`, the test does not need to derive them.
- `fig` (132): each of the 22 figures (`free` and 21 real ones, including all 6 drill) with rolls 1 and bars 4: styles trap, drill, boom bap, seeds 2 and 7; skel 0 or 0.67. These have rolls into snare and bar, tr segments.
- `forced` (32): `forced` on all lanes: five styles, seeds 2 and 7, fractions of on and off (0.15/0.15, 0.4/0.05, 0.05/0.4); plus SOURCE.
- `forced-roll` (36): forced on the percs lane (dense, 30% on, 20% off) on figures with rolls, pauses (`n = 0`) and tr segments, rolls 1, bars 4, four seeds (a step inside a roll).
- `forced-pause` (32): forced on and off on steps inside pauses (`stutter 1/64`: steps 12, 13, 28; `gaps and fills`: 4, 5, 20, 21), seeds 1..8.
- `forced-grid` (10): forced on the percs lane inside tr segments (drill figures with `grid`).
- `swing` (36): tight 0.5, 0, 1 and no field, swing 0, 0.32, 0.66, 1, grid 8 and 16 (boom bap, 16ths); plus drill with tr segments and triplet run at tight 0.5 and 0 on grid 8 (swing 0.5).
- `push` (24): push 0, 1, 2 x busy of all lanes 0, 1, 2; then one lane with busy 0 or 2 at push 0, 1, 2.
- `tape` (10): tape amt 1, all lanes: rev 1, rat 1, pitch 12 separately, all together, and the middle (rev 0.5, rat 0.5, pitch 7); seeds 2 and 7.
- `pools` (7): all pools empty, only percs empty, everything empty except tups; kit B. In the hits `slice = null`.
- `tapelanes` (18): `S.tape.lanes` from 9 sets (none, all, one at a time, pairs) at amt 0.6 and 1.
- `source` (6): the SOURCE style with the rhythm of the recording, rolls 1, bars 4, tight 0.5, figures `free`, `straight 8ths`, `triplet flick`.

The lock hashes the batches, the slice list and the rhythm (`.json`); `.f32` is not hashed. The batches take about 17 MB.
