// The engine works at 48 kHz, the host at any rate: the loop and the one-off sounds are made again at the rate of
// the host with juce::WindowedSincInterpolator. Not for the audio thread: these allocate. An input within full scale
// gives a result within full scale too (the swing between samples over 1 is scaled away).
#pragma once

#include <cstddef>
#include <span>
#include <vector>

namespace tt::plugin::audio
{

// The loop at another length. The input is taken as one cycle of an endless loop, so the end of the result runs
// into its start without a break. out[i] is the input at i * in.size() / outLen. Empty input or outLen 0: empty.
std::vector<float> resampleLoop (std::span<const float> in, std::size_t outLen);

// A one-off sound at another rate: silence before and after it. out[i] is the input at i * rateIn / rateOut.
std::vector<float> resampleShot (std::span<const float> in, double rateIn, double rateOut);

} // namespace tt::plugin::audio
