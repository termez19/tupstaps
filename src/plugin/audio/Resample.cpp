#include "plugin/audio/Resample.h"

#include <algorithm>
#include <cmath>

#include <juce_audio_basics/juce_audio_basics.h>

namespace tt::plugin::audio
{

namespace
{

// What the interpolator is late by, in input samples: after k samples went in, it gives the input at
// k - 1 - kLatency + (its fraction) (juce_Interpolators.h, WindowedSincTraits::valueAtOffset).
constexpr int kLatency = 100;
constexpr std::size_t kMaxOut = std::size_t { 1 } << 28;

// ext is the input with `lead` samples before its position 0 and enough after its end. The first lead + kLatency
// samples go in at speed 1 and what comes out is dropped: after that the next output is exactly position 0.
std::vector<float> run (const std::vector<float>& ext, int lead, std::size_t outLen, double ratio)
{
    juce::WindowedSincInterpolator sinc;
    sinc.reset();
    const int pre = lead + kLatency;
    std::vector<float> out (std::max (outLen, static_cast<std::size_t> (pre)));
    sinc.process (1.0, ext.data(), out.data(), pre);
    sinc.process (ratio, ext.data() + pre, out.data(), static_cast<int> (outLen));
    out.resize (outLen);

    // Between the samples a loud mix can swing a little over its peaks (up to about 0.3 dB): a mix within full scale
    // stays within it at any rate, the whole result a touch quieter, so nothing clips.
    const auto absLess = [] (float a, float b) { return std::fabs (a) < std::fabs (b); };
    const float inPeak = ext.empty() ? 0.0f : std::fabs (*std::max_element (ext.begin(), ext.end(), absLess));
    const float outPeak = out.empty() ? 0.0f : std::fabs (*std::max_element (out.begin(), out.end(), absLess));
    if (inPeak <= 1.0f && outPeak > 1.0f)
    {
        const float k = 1.0f / outPeak;
        for (float& v : out) v *= k;
    }
    return out;
}

// The samples that go in for outLen samples out, with a few to spare.
std::size_t inputNeed (std::size_t outLen, double ratio)
{
    return static_cast<std::size_t> (std::ceil (static_cast<double> (outLen) * ratio)) + 4;
}

} // namespace

std::vector<float> resampleLoop (std::span<const float> in, std::size_t outLen)
{
    const std::size_t n = in.size();
    if (n == 0 || outLen == 0 || outLen > kMaxOut) return {};
    if (outLen == n) return { in.begin(), in.end() };

    const double ratio = static_cast<double> (n) / static_cast<double> (outLen);
    const int lead = kLatency;   // the end of the loop comes before its start
    const std::size_t pre = static_cast<std::size_t> (lead + kLatency);
    std::vector<float> ext (pre + inputNeed (outLen, ratio));
    std::size_t src = (n - static_cast<std::size_t> (lead) % n) % n;
    for (float& v : ext)
    {
        v = in[src];
        if (++src == n) src = 0;
    }
    return run (ext, lead, outLen, ratio);
}

std::vector<float> resampleShot (std::span<const float> in, double rateIn, double rateOut)
{
    const std::size_t n = in.size();
    if (n == 0 || ! (rateIn >= 1.0) || ! (rateOut >= 1.0) || ! std::isfinite (rateIn) || ! std::isfinite (rateOut))
        return {};
    if (rateIn == rateOut) return { in.begin(), in.end() };

    const double ratio = rateIn / rateOut;
    const double want = std::ceil (static_cast<double> (n) * rateOut / rateIn - 1.0e-9);
    if (! (want >= 1.0) || want > static_cast<double> (kMaxOut)) return {};
    const std::size_t outLen = static_cast<std::size_t> (want);
    std::vector<float> ext (static_cast<std::size_t> (kLatency) + std::max (n, inputNeed (outLen, ratio)), 0.0f);
    std::copy (in.begin(), in.end(), ext.begin());
    return run (ext, 0, outLen, ratio);
}

} // namespace tt::plugin::audio
