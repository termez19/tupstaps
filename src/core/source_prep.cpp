#include "core/source_prep.h"

#include <cmath>
#include <cstddef>

#include "core/demo.h"
#include "core/jsmath.h"

namespace tt
{

// index.html:1584-1586
//   const len = Math.min(ch[0].length, Math.round(rate * 90)), k = rate / SR, n = Math.floor(len / k), x = new Float32Array(n);
//   for (const d of ch) for (let i = 0; i < n; i++) { const p = i * k, i0 = p | 0, f2 = p - i0;
//     x[i] += ((d[i0] || 0) + ((d[i0 + 1] || 0) - (d[i0] || 0)) * f2) / ch.length; }
//   T.normalize(x);
PreparedSource prepareSource (std::span<const std::span<const float>> ch, double rate, double sr)
{
    PreparedSource out;
    if (ch.empty() || ! std::isfinite (rate) || ! std::isfinite (sr) || ! (rate > 0.0) || ! (sr > 0.0)) return out;

    const double size0 = static_cast<double> (ch[0].size());
    const double len = jsMin (size0, jsRound (rate * 90.0));
    const double k = rate / sr;
    const double nd = std::floor (len / k);
    out.cut = size0 > len;
    if (! (nd >= 1.0) || nd > 2147483647.0) return out;   // p | 0 of the page is a 32 bit number
    const std::size_t n = static_cast<std::size_t> (nd);
    out.x.assign (n, 0.0f);

    const double count = static_cast<double> (ch.size());
    for (const std::span<const float> d : ch)
    {
        // d[i] || 0: a sample that is not there, a NaN and a zero are all 0
        const auto at = [d] (std::size_t i) -> double
        {
            if (i >= d.size()) return 0.0;
            const double v = static_cast<double> (d[i]);
            return (std::isnan (v) || v == 0.0) ? 0.0 : v;
        };
        for (std::size_t i = 0; i < n; ++i)
        {
            const double p = static_cast<double> (i) * k;
            const std::size_t i0 = static_cast<std::size_t> (p);
            const double f2 = p - static_cast<double> (i0);
            const double a = at (i0), b = at (i0 + 1);
            out.x[i] = f32 (static_cast<double> (out.x[i]) + (a + (b - a) * f2) / count);   // x is a Float32Array
        }
    }
    normalize (out.x);
    return out;
}

PreparedSource prepareSource (const std::vector<std::vector<float>>& channels, double rate, double sr)
{
    std::vector<std::span<const float>> spans;
    spans.reserve (channels.size());
    for (const auto& c : channels) spans.emplace_back (c);
    return prepareSource (std::span<const std::span<const float>> (spans), rate, sr);
}

} // namespace tt
