# kind bytes

Stage `ref/stages/bytes.mjs`. Byte formats and names: `wav24` (`dsp.js:1053`), `crc32` (`dsp.js:1174`), `zipStore` (`dsp.js:1180`), `kitMap` (`dsp.js:1109`),
`noteName` (`dsp.js:1106`), `midiNotes` (`dsp.js:1124`), `midiFile` (`dsp.js:1153`). 23 cases. The result is compared exactly (bytes, strings, integers). The lock hashes `.json` and `.bin`.

## wav24: `bytes-wav24-<name>` (special, sine44100, noise, one)
`params`: `{ name, sr, samples }`. `files.input`: an `.f32` file with the samples (float32 LE, values outside -1..1, exactly half a step `(k+0.5)/8388607`, `-0`, 1e-9, a single sample),
`files.result`: `.wav.bin`, mono 24-bit PCM, 44-byte header, `round(x * 8388607)` with JS rounding, clamped to [-8388608, 8388607]. Call: `wav24(Float32Array, sr)`.

## crc32: `bytes-crc32`
`files.input`: `bytes.crc32.json`: `{ cases: [ { name, hex } ] }` (10 inputs: empty, a, abc, 123456789, fox, UTF-8, zeros, 0xFF, 0..255, 1000 random bytes).
`files.result`: `[ { name, crc } ]`, `crc` is an unsigned 32-bit number.

## zipStore: `bytes-zip-three`, `bytes-zip-withEmpty`
`params.files`: `[ { name, size } ]` (UTF-8 names, with a nested path and non-ASCII). `files.file0`, `file1`, ...: `.bin` files with the file contents in the order of `params.files`.
`files.result`: the zip bytes (store, no compression, default date 2026-01-01 00:00:00, UTF-8 flag 0x0800). Call: `zipStore(files)` without a date. In `withEmpty` the first file is empty (length 0, crc 0).

## noteName: `bytes-notename`
`files.result`: `[ { note, name } ]` for 0..127 (36 = C1, 0 = C-2).

## kitMap: `bytes-kitmap-<pools>-<mode>`
Pools: `real` and `realB` (real pools of kitchen 48000 / 0.55: the kit from `pickKit(size 8 / 5, seed 1 / 2)`), `crowded` (3, 5, 4, 7, 6 slices: in gm mode there are not enough notes and the
fallback from 60 upward is used), `sparse` (0, 1, 0, 7, 0), `single` (one slice in tups). Modes `pads` and `gm`.
`files.input`: `{ mode, pools: [ [id...] x 5 ] }`. `files.result`: `[ { slice (id), lane, idx, note, name } ]` (a name looks like `01 tups kick C1.wav`). For the test a slice is any object with an `id`.

## midiNotes and midiFile: `bytes-midi-<name>` (normal, rolls, tr, stutter, onebar)
`params`: `{ style, hat, rolls, bars, bpm, seed, mode, ppq, name, notes, rat2, rat3 }`.
- `normal`: boom bap, 2 bars, pads mode, a name with a non-ASCII character (`& 127`).
- `rolls`: trap, figure `triplet run`, rolls 1 (hits with `roll`), gm mode, a name longer than 100 characters (cut to 100).
- `tr`: drill, `uk drill flick` (hits with `sub`, tr segments), swing 0.2.
- `stutter`: boom bap, tape amt 1 rat 1 on all lanes (hits with rat 2 and 3), gm mode, ppq 960.
- `onebar`: house, 1 bar, bpm 123, ppq 96, empty name (`tupstaps` goes into the file), kit B.
`files.input`: `{ bpm, name, ppq (null = default 480), mode, pools, kit: [ { slice, lane, idx, note, name } ], pattern }`. `pattern` is in the compact format of the pattern stage
(`docs/pattern.md`: `[s, t, rep, forced, slice id, gain, rev, rat, rate, semis, roll, of, sub]`; `t`, `gain`, `rat`, `slice` are needed; also `steps`, `sd`, `dur`). Calls:
`midiNotes(pat, kit, ppq)`, then `midiFile(m, bpm, name)`.
`files.notes`: the result of `midiNotes`: `{ notes: [ { tick, len, note, vel, lane, s } ], ppq, total }` (exact). `files.result`: `.mid.bin`, the bytes of `midiFile` (exact).
