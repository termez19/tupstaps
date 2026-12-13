#include "core/rhythm.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

#include "core/jsmath.h"
#include "core/state.h"
#include "core/tables.h"

namespace tt
{

namespace
{
    constexpr double kPi = 3.14159265358979323846;   // Math.PI

    struct Event
    {
        double t = 0;
        int l = 0;
        double w = 0;
    };

    // ((x % 16) + 16) % 16 with the JS % (the sign of the dividend): x is a whole number, may be negative.
    int mod16 (double x)
    {
        return static_cast<int> (std::fmod (std::fmod (x, 16.0) + 16.0, 16.0));
    }
}

// dsp.js:533-569
std::optional<Rhythm> sourceRhythm (std::span<const Slice> slices, double sr)
{
    std::vector<Event> ev;
    for (const Slice& s : slices)
        if (! s.off)
            ev.push_back ({ s.start / sr, classOf (s), 0.5 + 0.5 * jsMin (1.0, s.strength) });
    if (ev.size() < 6)
        return std::nullopt;

    // best = { bpm, st, score, fit, ph }
    bool haveBest = false;
    double bestBpm = 0, bestSt = 0, bestScore = 0, bestFit = 0, bestPh = 0;
    for (double bpm = 70; bpm <= 160; bpm += 0.25)
    {
        const double st = 60 / bpm / 4;
        double re = 0, im = 0, rb = 0, ib = 0, sw = 0;
        for (const Event& e : ev)
        {
            const double a = 2 * kPi * e.t / st;
            const double b = a / 4;
            re += e.w * jsm::cos (a);
            im += e.w * jsm::sin (a);
            rb += e.w * jsm::cos (b);
            ib += e.w * jsm::sin (b);
            sw += e.w;
        }
        const double fit = 0.7 * jsm::hypot (re, im) / sw + 0.3 * jsm::hypot (rb, ib) / sw;
        const double prior = jsm::exp (-jsm::pow (jsm::log2 (bpm / 100), 2) / 0.5);
        const double score = fit * (0.7 + 0.3 * prior);
        if (! haveBest || score > bestScore)
        {
            haveBest = true;
            bestBpm = bpm;
            bestSt = st;
            bestScore = score;
            bestFit = fit;
            bestPh = std::atan2 (im, re);   // V8 atan2 is not ported to jsm; the system one is used
        }
    }

    const double t0 = bestPh / (2 * kPi) * bestSt;
    std::vector<double> steps;
    steps.reserve (ev.size());
    for (const Event& e : ev)
        steps.push_back (jsRound ((e.t - t0) / bestSt));   // may be negative

    static constexpr std::array<double, 16> M { 1, 0, .2, 0, .6, 0, .2, 0, .8, 0, .2, 0, .6, 0, .2, 0 };
    int rot = 0;
    double rs = -std::numeric_limits<double>::infinity();
    for (int r = 0; r < 16; ++r)
    {
        double sc = 0;
        for (std::size_t i = 0; i < ev.size(); ++i)
        {
            const int p = mod16 (steps[i] - r);
            const int l = ev[i].l;
            sc += l == 0 ? 2 * M[static_cast<std::size_t> (p)] : l == 1 ? (p == 4 || p == 12 ? 1.5 : 0.0) : 0.3 * M[static_cast<std::size_t> (p)];
        }
        if (sc > rs)
        {
            rs = sc;
            rot = r;
        }
    }

    std::array<std::array<double, 16>, kLanes> hist {};
    std::array<int, kLanes> cnt {};
    for (std::size_t i = 0; i < ev.size(); ++i)
    {
        const int p = mod16 (steps[i] - rot);
        hist[static_cast<std::size_t> (ev[i].l)][static_cast<std::size_t> (p)] += ev[i].w;
        cnt[static_cast<std::size_t> (ev[i].l)]++;
    }

    Rhythm out;
    const auto& loose = findStyle ("loose")->base;   // STYLES.loose.base
    for (std::size_t l = 0; l < static_cast<std::size_t> (kLanes); ++l)
    {
        const auto& h = hist[l];
        const double m = *std::max_element (h.begin(), h.end());
        const auto& lo = loose[l];
        if (cnt[l] < 2 || m <= 0)
            out.base[l] = lo;
        else
            for (std::size_t p = 0; p < 16; ++p)
                out.base[l][p] = jsMin (1.0, 0.85 * h[p] / m + 0.15 * lo[p]);
    }
    out.bpm = static_cast<int> (jsRound (bestBpm));
    out.fit = bestFit;
    return out;
}

} // namespace tt
