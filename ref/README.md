# ref: golden reference data for the C++ tests

The script runs the prototype (`ref/js/dsp.js`, a byte copy of the original prototype `dsp.js`, do not edit) on fixed inputs and writes
the golden data. The C++ tests compare against it. Principle: each stage writes its own input too. The stage test takes its input from golden,
not from the previous C++ stage.

## Running

```
node ref/make-golden.mjs --out build-golden               # all stages (about 3 s)
node ref/make-golden.mjs --out build-golden --only rng     # one stage (stage file name or kind)
node ref/make-golden.mjs --out build-golden --write-lock   # generate and write ref/lock/<kind>.json
node ref/make-golden.mjs --out build-golden --check-lock   # check an already generated directory against the lock (no generation)
```

Output directory in the repository: `build-golden/` (not added to git). With `--only` the manifest contains only the selected cases.
Exit code: 0 done, 1 self-check or lock mismatch, 2 bad invocation. There are no clocks and no `Math.random`: two runs give
identical bytes. At start the generator compares the sha256 of `ref/js/dsp.js` with the original prototype `dsp.js` (if the prototype is present).

## Common format

`<out>/manifest.json`: `{ version: 1, node, v8, dspSha, cases: [ { id, kind, params, files } ] }`.
`files` is an object role -> file name (flat names, no directories). File formats:
- `.json`: discrete data and tables, field names as in JS; `null` and `-0` are written the way `JSON.stringify` writes them.
- `.f32`, `.f64`: raw little-endian float32 and float64 (signals, slices, libm and RNG numbers).
- `.bin`: bytes (wav, mid, zip).

Generator self-check: no duplicate ids, every stage has cases, every case file is written, no files without a case,
all numbers in `.f32`/`.f64` are finite. The same file (a shared input) may be written by two stages if the bytes are identical.

## Stage interface

File `ref/stages/<name>.mjs` (alphabetical order; names starting with `_` are skipped): `export default { kind, run(ctx) }`.
`kind` is a string, or an array of strings if the stage writes several kinds (then the `kind` field is required in `addCase`).
`ctx`:
- `T`: the prototype (`TT`) with `T.__int`: internal functions and tables (fft, hann, detectOnsets, percentile, lowBands, bandEnergy,
  newBands, room, tilt, playInto, prob, clamp01, biquad, bq, ACC, LEN, GM, LOWF, BAND, NOTE_NAMES and others, the list is in
  `ref/load-dsp.mjs`). The `dsp.js` file on disk is not changed: the loader patches the text in memory.
- `addCase({ id, kind?, params, files })`: a manifest case. `id` is from `[A-Za-z0-9._+-]`, unique across the whole manifest.
- `writeJson(name, obj)`, `writeF32(name, arr)`, `writeF64(name, arr)`, `writeBytes(name, u8)`: write a file into `outDir`
  and return its name (put it into `files`).
- `source(name, sr)`: a cached signal, `{ name, sr, x: Float32Array, truth, meta }`. Names: `kitchen`, `junk drawer`
  (prototype demos), `impulses`, `tempo100` (synthetic, `ref/lib/synth.mjs`). Do not modify `x`: the cache is shared.
- `outDir`.

A new stage means new files: `ref/stages/<name>.mjs`, `ref/docs/<name>.md`, `ref/lock/<kind>.json`. Do not edit other people's files.
Shared helpers are in `ref/lib/` (`srcfiles.mjs`: `writeSignal(ctx, name, sr)` writes an input signal under the shared name
`src.<name>.<sr>.f32`).

## Lock

`ref/lock/<kind>.json`: `{ kind, v8, files: { name: sha256 } }`. The lock covers the `.json`, `.bin` and `.f64` files of the kind's cases;
`.f32` (audio and slice data) is not hashed. `--check-lock`:
- hashes differ with the same V8 version: line `FAIL lock <kind>`, exit code 1;
- no `ref/lock/<kind>.json` for a kind from the manifest: `FAIL`, exit code 1;
- V8 version in the lock is different: a line `SKIP lock: another node version (...)`, exit code 0 for this kind.

### After a node update

The lock hashes are tied to the V8 version: floating point numbers (`Math.sin`, `exp`, `hypot` and others) depend on the V8 libm, and after
a node update some numbers may differ in the last bit. After an update the check prints a `SKIP lock:` line
and does not fail. Recompute the lock with `node ref/make-golden.mjs --out build-golden --write-lock` and
commit the result as a separate commit, "ref: recompute lock for node X". Before that, look at `git diff ref/lock`: if
the hashes of the `.json` files of discrete stages (analysis, tables) changed, it is not only libm and the difference must be investigated.

## Stages and descriptions

| kind | stage file | description |
|---|---|---|
| rng | stages/rng.mjs | docs/rng.md |
| libm | stages/libm.mjs | docs/libm.md |
| tables | stages/tables.mjs | docs/tables.md |
| demo, source | stages/sources.mjs | docs/sources.md |
| analysis | stages/analysis.mjs | docs/analysis.md |

The other stages (grid, rhythm, kit, sounddice, pattern, render, bytes, session, curve_edit, export, prepare) follow
the same pattern, each in its own file under `stages/`, most with a description under `docs/`.
