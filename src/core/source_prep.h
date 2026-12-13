// A dropped file made ready to be a source: the first 90 s, mono, at the rate of the engine, peak 1.
// A literal port of proto/index.html:1583-1586 (prepareFile of ref/session.mjs). Decoding the file is not here (the
// input is the decoded channels), and neither is the 24 bit grid of a saved project (quantize24, another module).
// Not for the audio thread: it allocates.
#pragma once

#include <span>
#include <vector>

namespace tt
{

struct PreparedSource
{
    std::vector<float> x;   // mono, peak 1 (silence stays silence)
    bool cut = false;       // the file is longer than 90 s: "only the first 90 s are used" (index.html:1589)
};

// channels: the channels of the file (the length of the first one is the length of the file; a sample that a
// shorter channel does not have, and a NaN, count as 0), rate: the sample rate of the file, sr: the rate wanted.
// len = min(length, round(rate * 90)), k = rate / sr, n = floor(len / k) samples, each the mean of the channels read
// with linear interpolation at i * k; then normalize. No channels, or a rate that is not a positive finite number,
// give an empty result.
PreparedSource prepareSource (std::span<const std::span<const float>> channels, double rate, double sr);

// The same for channels kept as vectors.
PreparedSource prepareSource (const std::vector<std::vector<float>>& channels, double rate, double sr);

} // namespace tt
