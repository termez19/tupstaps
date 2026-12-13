# kind rhythm

Stage `ref/stages/rhythm.mjs`. `sourceRhythm(slices, sr)` (`dsp.js:533`): the tempo, `fit` and the `base` tables from the recorded rhythm of a source.
29 cases `rhythm-<name>`. Tolerances: `bpm` exact, `fit` and the numbers in `base` rel 1e-9.

## Input (`files.input`, `rhythm.<name>.input.json`)
`{ sr, slices: [ { id, start, strength, auto, cls, off } ] }`: the C++ test builds slices from here, `sourceRhythm` does not read the other slice fields
(it uses `off`, `start`, `strength`, `cls || auto`). `sr` is the sample rate in Hz (`params.sr` is the same).
`start` is integer samples, `strength` is a float32 as a number, `cls` is often `null`, `off` is a bool.

## Result (`files.result`, `rhythm.<name>.json`)
`null` (fewer than 6 non-disabled events) or `{ bpm, fit, base }`: `bpm` is an integer (`round(best.bpm)`), `fit` is a number, `base` is an object with the keys
`tups, taps, percs, tones, texture`, each with 16 numbers.

## Cases
- Real ones, 15 cases `rhythm-<name>-<sr>-s<sens>`, for example `rhythm-kitchen-48000-s0.55`: slices from `T.analyze(x, sr, sens)` of the same sources and sens as in the
  analysis stage (kitchen 48000, junk drawer 48000, kitchen 44100, impulses 48000, tempo100 48000; sens 0.3, 0.55, 0.8). `params.analysis`
  is the id of the analysis case. The result is not `null` in all 15 (each has at least 12 slices); `null` is checked by the synthetic cases.
- Synthetic `rhythm-syn-*`: the slices are assembled by hand (`params.synthetic` describes them): `syn-null5` (5 events, `null`), `syn-null-off` (8 events,
  3 disabled, `null`), `syn-six` (exactly 6 events), grooves 70, 90 (with an offset and jitter), 100 (the first event at the start of the file),
  120 (two and five lanes), 160 bpm, `syn-cls` (manual class `cls` and `off`), `syn-random21..23` (24 random events), `syn-sr44100`
  (44100 Hz). The tempo found by `sourceRhythm` may differ from the tempo the groove was built with (for example 70 gives 140): this is the behaviour
  of the prototype, the comparison is against the golden data, not against the intended tempo.
