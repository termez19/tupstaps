#include "core/grid.h"

#include <cmath>

#include "core/jsmath.h"

namespace tt
{

// dsp.js:591-598
double evalCurve (std::span<const CurvePt> pts, double x)
{
    if (pts.empty())
        return 0.0;
    if (x <= pts[0].x)
        return pts[0].y;
    for (std::size_t i = 0; i + 1 < pts.size(); ++i)
    {
        const CurvePt& a = pts[i];
        const CurvePt& b = pts[i + 1];
        if (x <= b.x)
        {
            double dx = b.x - a.x;
            if (dx == 0.0 || dx != dx)   // (b.x - a.x) || 1
                dx = 1.0;
            return a.y + (b.y - a.y) * ((x - a.x) / dx);
        }
    }
    return pts.back().y;
}

// dsp.js:600-603
double weight (const Tables& tb, int l, int p, double o)
{
    const auto& b = tb[static_cast<std::size_t> (l)];
    return (1 - o) * b[static_cast<std::size_t> (p)]
           + o * (0.85 * b[static_cast<std::size_t> ((p + 1) % 16)] + 0.15 * b[static_cast<std::size_t> ((p + 3) % 16)]);
}

// dsp.js:604
double prob (double w, double d)
{
    return clamp01 (w * 2 * d + jsMax (0.0, d - 0.75) * 0.6);
}

// dsp.js:613-618
double swingPos (double p, double swing, int grid)
{
    const double half = grid == 8 ? 2 : 1;
    const double u = 2 * half;
    const double sw = (swing == 0.0 || swing != swing) ? 0.0 : swing;   // swing || 0
    const double sh = clamp01 (sw) * half * 0.5;
    const double b = std::floor (p / u) * u;
    const double q = p - b;
    return b + (q < half ? q * (half + sh) / half : half + sh + (q - half) * (half - sh) / half);
}

// dsp.js:620-622
double hitTime (double s, const State& st, double sd, double hum)
{
    return jsMax (0.0, swingPos (s, st.swing, st.swingGrid) * sd + (hum - 0.5) * 2 * (1 - tightOf (st)) * kLooseMs / 1000);
}

// dsp.js:624
double snapUnit (int bars, std::string_view mode)
{
    return mode == "bar" ? 1.0 / bars
           : mode == "beat" ? 1.0 / (bars * 4)
           : mode == "16th" ? 1.0 / (bars * 16)
                            : 0.0;
}

// dsp.js:625-628
double snapX (double x, int bars, std::string_view mode)
{
    const double u = snapUnit (bars, mode);
    return u != 0.0 ? clamp01 (jsRound (x / u) * u) : x;
}

} // namespace tt
