# kind render

Stage `ref/stages/render.mjs`. Rendering on real kitchen slices (sens 0.55): `renderStems` (`dsp.js:854`), `mix` (`dsp.js:921`, fast `noRoom` and full),
`laneStems` (`dsp.js:1070`), `renderHit` (`dsp.js:1092`) and the internal `tilt` (`dsp.js:884`), `room` (`dsp.js:894`), `playInto` (`dsp.js:839`). 26 cases. The `.f32` format: float32 little-endian.
Audio tolerance: `maxAbs <= 1e-5` and residual `<= -100 dB`. The numbers `peak`, `peakFast`, `laneGain` rel 1e-9. The lock hashes only `.json` (inputs and numbers), `.f32` is not hashed.

## Slices
`render.slices.48000.json` + `render.slices.48000.data.f32` and the same for 44100 (kitchen 44100 sens 0.55): the `analysis` result format (`{ slices: [...] }`, data one after another, `rev` is not written, it is the
mirror of the data). Case files: `slicesFrom` and `data` (for `loadSlices`). A slice with `id` equals the index in the array.

## Render cases `render-<name>` (14 cases, 120 bpm)
Names: `neutral-boombap` (2 bars, 48000), `neutral-trap-44100` (1 bar, 44100), `neutral-drill` (1 bar, 48000), `snd-pitch` (pitch +5 on lanes 0, 2, 4 and -7 on 1, 3), `snd-decay` (0.4),
`snd-tone-up` (+0.8), `snd-tone-down` (-0.8), `snd-space` (0.6 on lanes 0..2), `tape` (amt 1, rev 0.5, rat 0.6, pitch 7, all lanes), `dirt-soft`, `dirt-hard`, `dirt-fold` (amt 0.7),
`mute` (lanes 1 and 2 muted, lane 2 has space 0.4), `db` (+6, +6, -12, +6, 0). The other cases are 1 bar, 48000, 'boom bap'. The tones and texture lanes have `busy` 3 so that they have hits
(texture has no room limit `1e9`).
- `params`: `{ style, hat, bars, seed, sr, bpm, hits: [number of hits per lane], note }`.
- `files.input`: `render.<name>.in.json`: `{ sr, S, pools, pattern }`. `S` in full (`snd`, `lanes`, `dirt`, `tape` and the rest), `pools` 5 lists of ids, `pattern` in the compact format of the pattern stage
  (`docs/pattern.md`: `[s, t, rep, forced, slice id, gain, rev, rat, rate, semis, roll, of, sub]`; `steps`, `sd`, `dur`). The test restores the hits (slice by id, `rev` = mirror) and calls the port.
- The result (length `N = max(1, round(dur * sr))`):
  - `files.stems`: `render.<name>.stems.f32`: 5 lanes one after another, N samples each, `renderStems(pat, sr, S)`.
  - `files.mixFast`: `mix(stems, S, sr, true)`, N samples; `files.mix`: `mix(stems, S, sr, false)` (with the room).
  - `files.laneStems`: `laneStems(stems, S, sr).stems`, 5 lanes one after another, N each.
  - `files.result`: `render.<name>.json`: `{ sr, N, peak, peakFast, laneGain }`: `peak` of the full mix, `peakFast` of the fast one (both `min(pk, 0.89)`), `laneGain` the common gain of `laneStems`.
- Compare the stems with the stems of the port (first `renderStems` from the input), while `mix` and `laneStems` can also be fed the recorded stems (the stems are recorded as Float32, as JS stores them).

## renderHit: `render-hit1` .. `render-hit3` (+ `render-hit4`)
`params`: `{ lane, slice, sound, sr, length }`. `files.input`: `{ sr, slice, lane, snd }`: the first slice of the lane pool (hit1 kick: pitch -5, decay 0.6, tone -0.5; hit2 snare: pitch 3, tone 0.8, space 0.2;
hit3 hat: pitch 7, decay 0.3), `hit4` is the second kick slice without a sound setting (`snd` = null, `NEUTRAL` in JS). The slices come from `slicesFrom` and `data` of the case (48000). `files.result`: `.f32`, one shot.

## tilt: `render-tilt-<p|m><t>-<sr>`
`params`: `{ t, sr, length }`: tone 0.8 and -0.8 at 48000, -0.3 and 0.2 at 44100. `files.input`: `.in.f32` (noise and a decaying tone), `files.result`: `.f32`, `tilt` applied to a copy (in place).

## room: `render-room-<sr>-<N>`
`params`: `{ sr, length, warmup }`: (48000, 6000), (44100, 3000), (48000, 90000: longer than the 1.6 s warm-up). `files.input`: `.in.f32` (impulses every 1500 samples and noise 0.05), `files.result`: the output of `room(x, sr)`, N samples.

## playInto: `render-playinto`
`files.input`: `{ ring: 700, calls: [ { rate, start, maxLen, g, fade } ] x 12 }`, `fade = null` means not set (`undefined` in JS, 240). `maxLen` 1e9 means no limit.
A `Float32Array(700)` ring of zeros, the calls one after another on the same ring. `files.data`: 400 samples. `files.result`: the ring after each call, 12 x 700 samples one after another.
Special calls: a start outside the ring and a negative one (the ring), wrapping past the end, `maxLen` 0, `fade` 1 and longer than the length.
