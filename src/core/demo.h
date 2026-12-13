// Demo sources: 'kitchen' and 'junk drawer', 8 s of synthetic sounds (dsp.js:962-1051). A literal port: the order of
// the draws of the random generator is part of the result, and some draws are inside the loops over samples, so the
// content depends on the sample rate. Not for the audio thread: allocates.
#pragma once

#include <span>
#include <string_view>
#include <vector>

#include "core/types.h"

namespace tt
{

// One-pole-pair filter of the prototype (dsp.js:963-977), double state.
struct Biquad
{
    double b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
};
enum class BiquadType { lp, hp, bp };

// biquad(type, f, q, sr) (dsp.js:963-971)
Biquad biquad (BiquadType type, double f, double q, double sr);
// bq(f, v): one sample (dsp.js:972-976)
double bq (Biquad& f, double v);

struct DemoEvent
{
    double t = 0;   // seconds
    int type = 0;   // lane index
};

struct DemoSource
{
    std::vector<float> x;
    std::vector<DemoEvent> truth;
};

// The names of DEMOS (dsp.js:978-981): "kitchen" (seed 6), "junk drawer" (seed 23).
inline constexpr const char* kDemoNames[2] = { "kitchen", "junk drawer" };

// demoSource(name, sr) (dsp.js:983-1043). An unknown name gives an empty result (JS throws).
DemoSource demoSource (std::string_view name, double sr);

// Divides by the peak so that it becomes 1 (dsp.js:1045-1051); silence stays as it is.
void normalize (std::span<float> x);

}  // namespace tt
