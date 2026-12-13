// The grid: curves, weights, swing, hit time, snap. A literal port of proto/dsp.js:19, :591-627.
// Pure functions of numbers; safe on any thread (no allocation).
#pragma once

#include <span>
#include <string_view>

#include "core/types.h"

namespace tt
{

// const clamp01 = v => v < 0 ? 0 : v > 1 ? 1 : v (dsp.js:19). NaN stays NaN.
inline double clamp01 (double v) noexcept
{
    return v < 0 ? 0.0 : v > 1 ? 1.0 : v;
}

// The value of a drawn curve at x: linear between points, flat outside (dsp.js:591-598). pts is not empty
// (the prototype would throw); an empty curve gives 0.
double evalCurve (std::span<const CurvePt> pts, double x);

// The chance weight of step p (0..15) of lane l in the style tables, blended with the next steps by the offbeat
// amount o (dsp.js:600-603).
double weight (const Tables& tb, int l, int p, double o);

// From a weight w and a density d to a chance 0..1 (dsp.js:604).
double prob (double w, double d);

// Millisecond error of the hand at tight 0 (dsp.js:612).
inline constexpr double kLooseMs = 12;

// Where step p (in 16ths, may be a fraction) falls with swing; grid 8 or 16 (dsp.js:613-618).
double swingPos (double p, double swing, int grid);

// S.tight limited to 0..1 (dsp.js:619 `S.tight === undefined ? 1 : clamp01 (S.tight)`; the State field is never
// undefined, so a missing tight of the prototype is a State with tight = 1).
inline double tightOf (const State& s) noexcept
{
    return clamp01 (s.tight);
}

// The time of a hit in seconds: the swung place of step s times sd, plus the error of the hand hum (0..1) scaled
// by (1 - tight), not below 0 (dsp.js:620-622).
double hitTime (double s, const State& st, double sd, double hum);

// Snap: the step 0..1 of a loop of `bars` bars for the mode "off", "bar", "beat" or "16th"; 0 for any other
// (dsp.js:623-627).
double snapUnit (int bars, std::string_view mode);
double snapX (double x, int bars, std::string_view mode);

} // namespace tt
