# ref/js: prototype engine (do not edit)

`dsp.js` here is a byte copy of the engine from the original browser prototype (not part of this repository). It is the source of truth for the golden data of the whole port.
Do not edit or improve this file: any difference from the prototype breaks the comparison. When it starts, the generator `ref/make-golden.mjs`
compares the sha256 of this file with the prototype `dsp.js` (if the prototype is present) and fails on a mismatch.

sha256 of dsp.js: `7f5b0f35e36c7dbd68e709adb798d6c7cd6c7e97747081d2f4bdc9213b3fe80a`
