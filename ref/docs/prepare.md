# kind prepare

Stage `ref/stages/prepare.mjs`. Preparing a loaded file: `prepareFile(T, ch, rate, SR)` from `ref/session.mjs`, that is `index.html:1584-1586`, `1589` in the original browser prototype (not part of this repository).
The file channels are turned into mono at the page rate: the first 90 s (`Math.round(rate * 90)` samples), the mean of the channels, linear resampling, `normalize` (peak = 1). Decoding of the
file is not included: the input is already decoded channels. Three cases. Audio tolerance 1e-6; the length and the `cut` flag are exact. The lock hashes `.json`, not `.f32`.

The inputs are built only with `T.rng` (noise with a slowly changing level, no `Math.sin`), so two runs give the same bytes.

## Cases
| id | input | expected |
|---|---|---|
| `prepare-stereo-44100-48000` | 2 channels of 1 s, 44100 Hz, the channels differ (seeds 101, 102, levels 0.8 and 0.35) | 48000 samples, `cut` false |
| `prepare-mono-48000-48000` | 1 channel, 1 s, 48000 Hz (seed 201) | 48000 samples, `cut` false, the same signal, normalized |
| `prepare-cut-95s-4000` | 1 channel, 95 s, 4000 Hz (seed 301), target rate 4000 | 360000 samples (90 s), `cut` true |

## Case files
- `params`: `{ rate, sr, channels, inLength, outLength, cut }`. `rate` is the file rate, `sr` is the target rate (`SR` of the page).
- `files.ch0`, `files.ch1` (stereo only): `<id>.ch<i>.f32`, a file channel, float32 little-endian, `inLength` samples.
- `files.result`: `<id>.result.f32`, the output signal, `outLength` samples.
- `files.meta`: `<id>.meta.json`: `{ rate, sr, channels, inLength, outLength, cut }` (the same values as in `params`).

## What to check
The algorithm (`session.mjs`): `len = min(ch[0].length, round(rate * 90))`, `k = rate / sr`, `n = floor(len / k)`. For `i` from 0 to `n - 1`: `p = i * k`, `i0 = p | 0`, `f = p - i0`,
`x[i] += ((d[i0] || 0) + ((d[i0 + 1] || 0) - (d[i0] || 0)) * f) / channels` for each channel `d`; then division by the peak.
Details: `|| 0` replaces both a missing sample (past the end of the channel) and NaN with zero; for the last sample when resampling 44100 to 48000 the next sample past the end is read as 0;
when cutting to 90 s the interpolation reads the sample past the 90 s border if the file continues there (`cut-95s`, the last sample). Accumulation is done in float32 (`Float32Array x`), the order: channel is the outer loop, sample is the inner loop.
