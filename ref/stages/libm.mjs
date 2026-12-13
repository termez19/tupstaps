// libm: inputs and V8 outputs of the Math functions the engine uses. See ref/docs/libm.md.
const COUNT = 20000;
const uni = (r, a, b) => a + (b - a) * r();
const logu = (r, a, b) => Math.pow(10, uni(r, Math.log10(a), Math.log10(b)));   // log-uniform in [a, b]
const sgn = (r, a, b) => (r() < 0.5 ? -1 : 1) * logu(r, a, b);

// name, expression text, arity, input generator(r) -> array of arity numbers, function(args) -> number
const FUNCS = [
  ['hypot2', 'Math.hypot(a, b)', 2, (r) => [sgn(r, 1e-3, 1e3), sgn(r, 1e-3, 1e3)], (a) => Math.hypot(a[0], a[1])],
  ['hypot5', 'Math.hypot(a, b, c, d, e)', 5, (r) => [0, 1, 2, 3, 4].map(() => sgn(r, 1e-3, 1e2)), (a) => Math.hypot(a[0], a[1], a[2], a[3], a[4])],
  ['log1p', 'Math.log1p(x)', 1, (r) => [logu(r, 1e-3, 1e4)], (a) => Math.log1p(a[0])],
  ['log10', 'Math.log10(x)', 1, (r) => [logu(r, 1e-9, 1e3)], (a) => Math.log10(a[0])],
  ['exp', 'Math.exp(x)', 1, (r) => [uni(r, -30, 5)], (a) => Math.exp(a[0])],
  ['tanh', 'Math.tanh(x)', 1, (r) => [uni(r, -6, 6)], (a) => Math.tanh(a[0])],
  ['log', 'Math.log(x)', 1, (r) => [logu(r, 1e-6, 1e3)], (a) => Math.log(a[0])],
  ['log2', 'Math.log2(x)', 1, (r) => [logu(r, 20, 20000)], (a) => Math.log2(a[0])],
  ['sin', 'Math.sin(x)', 1, (r) => [sgn(r, 1e-3, 2000)], (a) => Math.sin(a[0])],
  ['cos', 'Math.cos(x)', 1, (r) => [sgn(r, 1e-3, 2000)], (a) => Math.cos(a[0])],
  ['pow2', 'Math.pow(2, x / 12)', 1, (r) => [uni(r, -60, 60)], (a) => Math.pow(2, a[0] / 12)],
  ['pow10', 'Math.pow(10, x / 20)', 1, (r) => [uni(r, -120, 24)], (a) => Math.pow(10, a[0] / 20)],
];

export default {
  kind: 'libm',
  run(ctx) {
    FUNCS.forEach(([name, expr, arity, gen, fn], idx) => {
      const seed = 1000 + idx, r = ctx.T.rng(seed);
      const inp = new Float64Array(COUNT * arity), out = new Float64Array(COUNT);
      for (let i = 0; i < COUNT; i++) {
        const a = gen(r);
        for (let k = 0; k < arity; k++) inp[i * arity + k] = a[k];
        out[i] = fn(a);
      }
      ctx.addCase({
        id: 'libm-' + name, params: { fn: name, expr, arity, count: COUNT, seed },
        files: { in: ctx.writeF64('libm.' + name + '.in.f64', inp), out: ctx.writeF64('libm.' + name + '.out.f64', out) },
      });
    });
  },
};
