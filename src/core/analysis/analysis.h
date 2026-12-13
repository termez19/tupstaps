// Analysis of a recording: onsets, slices, features, classes. A literal port of proto/dsp.js:31-319.
// Every function mirrors the JS one of the same name; the numbers match the reference (ref/docs/analysis.md).
// Not for the audio thread: these functions allocate.
#pragma once

#include <array>
#include <span>
#include <vector>

#include "core/types.h"

namespace tt
{

// In-place radix-2 FFT with the recurrent twiddle of the prototype (dsp.js:32-52). re.size() is a power of two
// and equals im.size(). Do not replace with a library FFT: the rounding of the recurrence is part of the reference.
void fft (std::span<double> re, std::span<double> im);

// Hann window of n points, 0.5 - 0.5 cos(2 pi i / (n - 1)) (dsp.js:54-59). The reference is valid until the next
// call on the same thread (a per-thread cache of the last n).
const std::vector<double>& hann (int n);

// Onset positions in samples, ascending, at least 45 ms apart (dsp.js:62-131).
std::vector<int> detectOnsets (std::span<const float> x, double sr, double sens);

// The element at share q of the sorted values, -120 for no values (dsp.js:133-136).
double percentile (std::span<const float> a, double q);
double percentile (std::span<const double> a, double q);

// The peak of |x| in each block of bs samples, float as in the Float32Array (dsp.js:138-146).
std::vector<float> blockEnv (std::span<const float> x, int bs);

// Cutoffs of lowBands: 40 * 2^(i / 2) Hz, i = 0..8 (dsp.js:152).
const std::array<double, 9>& lowFreqs();

// Low end under each cutoff of lowFreqs() as an amplitude 0..1 (dsp.js:153-165). d = slice data (peak 0.85).
std::array<double, 9> lowBands (std::span<const float> d, double sr);

// lowBands of a slice read at cutoff fc, linear between the half octaves (dsp.js:166-171).
double lowAt (const Slice& sl, double fc);

// Energy in the 5 bands of n samples of x from o; samples outside x are silence (dsp.js:178-195).
std::array<double, 5> bandEnergy (std::span<const float> x, int o, int n, double sr, bool rev);

// What is new at an onset (dsp.js:203-215).
struct NewBands
{
    std::array<double, 5> nb {};
    double fresh = 0, lowNew = 0;
};
NewBands newBands (std::span<const float> x, int s, int n, double sr);

// Features of a slice d (peak 0.85). nw = newBands of its onset in the recording; nullptr: of the slice alone
// (dsp.js:218-263).
Feat features (std::span<const float> d, double sr, const NewBands* nw = nullptr);

// The lane of a hit: 0 tups, 1 taps, 2 percs, 3 tones, 4 texture (dsp.js:274-282).
int classify (const Feat& f);

// Slices of a recording (dsp.js:284-319). Slice::id is the index in the result. fv and score stay zero (scoreSlices).
std::vector<Slice> analyze (std::span<const float> x, double sr, double sens);

} // namespace tt
