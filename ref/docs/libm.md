# kind libm

Stage `ref/stages/libm.mjs`. Inputs and results of `Math.*` from V8 (node) for the functions the engine uses.
One case per function: `libm-<fn>`; `fn` is one of: hypot2, hypot5, log1p, log10, exp, tanh, log, log2, sin, cos, pow2, pow10.

- `params`: `{ fn, expr, arity, count: 20000, seed }`. `expr` is the JS formula: `Math.hypot(a, b)`, `Math.hypot(a, b, c, d, e)`,
  `Math.log1p(x)`, `Math.log10(x)`, `Math.exp(x)`, `Math.tanh(x)`, `Math.log(x)`, `Math.log2(x)`, `Math.sin(x)`,
  `Math.cos(x)`, `Math.pow(2, x / 12)`, `Math.pow(10, x / 20)`. `seed` is the `T.rng` seed for the inputs (1000 + the function number).
- `files.in`: `libm.<fn>.in.f64`, `count * arity` float64 values, tuples one after another: `[a0, b0, a1, b1, ...]`.
- `files.out`: `libm.<fn>.out.f64`, `count` float64 values, the function result on the i-th tuple.

Input ranges (the sign is random where `±` is shown): hypot2 `±[1e-3, 1e3]` both; hypot5 `±[1e-3, 1e2]` all five;
log1p `[1e-3, 1e4]`; log10 `[1e-9, 1e3]`; exp `[-30, 5]`; tanh `[-6, 6]`; log `[1e-6, 1e3]`; log2 `[20, 20000]`;
sin and cos `±[1e-3, 2000]`; pow2 input x (semitones) `[-60, 60]`, output `2^(x/12)`; pow10 input x (dB) `[-120, 24]`, output `10^(x/20)`.
(Uniform on a linear scale for exp, tanh, pow2, pow10, otherwise uniform on a log scale.)

C++ comparison: `jsm::hypot` exact (bitwise); the others: a report of differences, at most 1 ulp.
The lock hashes of this stage depend on the V8 version (`ref/README.md`, "After a node update").
