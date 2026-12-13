# kind rng

Stage `ref/stages/rng.mjs`. The mulberry32 reference (`dsp.js:21-29`): `T.rng(seed)()` gives values in [0, 1).

Cases: `rng-<seed>` for seed 1, 6, 23, 0, 4294967295 (checks unsigned handling and zero).
- `params`: `{ seed, count: 10000 }`.
- `files.values`: `rng.<seed>.f64`, 10000 float64 values one after another, the first 10000 calls of `r()` with a fresh `rng(seed)`.

C++ comparison: exact (bitwise). There is no tolerance. The value = `uint32 / 4294967296`, so `value * 4294967296` is an integer.
