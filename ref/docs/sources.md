# kind demo and source

Stage `ref/stages/sources.mjs` (writes two kinds). The input signals for analysis and for the render stages. The synthetic generators:
`ref/lib/synth.mjs`. All signals are mono `Float32Array`.

Cases of kind `demo` (`T.demoSource(name, sr)`, `dsp.js:983`, 8 s): `demo-kitchen-48000`, `demo-junk-drawer-48000`,
`demo-kitchen-44100`. The demo content depends on sr (RNG calls inside the per-sample loops), so sr is part of the case.
Cases of kind `source` (synthetic): `source-impulses-48000`, `source-tempo100-48000`.

For each case:
- `params`: `{ name, sr, length }`, `name` with a space as in JS (`junk drawer`), `length` is the number of samples.
- `files.signal`: `src.<name>.<sr>.f32` (the space in the name is replaced by `-`: `src.junk-drawer.48000.f32`), float32 LE, `length` samples.
  The same file is referenced in `files.input` of the analysis cases (the stages write it with the same bytes).
- `files.truth`: `src.<name>.<sr>.truth.json`: `{ name, sr, length, meta, truth }`.
  - demo: `truth` is `[ { t, type } ]` (seconds and class, as `demoSource` returns), `meta: { demo: true }`.
  - `impulses` (4 s, 12 events, a white noise background of 0.0005): `truth` is `[ { sample, t, type: 'click' | 'sine', amp, freq } ]`;
    `click`: samples `x[p] += amp`, `x[p+1] -= 0.6 amp`, `x[p+2] += 0.2 amp`, `freq: null`; `sine`: a decaying sine
    100..2000 Hz, 0.25 s. `sample` is the start position of the event, `t = sample / sr`. `meta: { durationSec: 4 }`.
  - `tempo100` (8 s, a grid of 16th notes of 0.15 s, 100 bpm; kick on steps 0, 6, 10, snare 4, 12, hat on the other even steps; peak 0.9):
    `truth` is `[ { sample, t, lane: 'tups' | 'taps' | 'percs', step } ]`, `step` 0..15 within the bar.
    `meta: { bpm: 100, stepSec: 0.15, durationSec: 8 }`.

C++ comparison: the demo audio with a tolerance (`maxAbs <= 1e-5`, residual `<= -100 dB`); the synthetic signals serve only as input.
The lock hashes `truth.json` (the `.f32` signals are not hashed).
