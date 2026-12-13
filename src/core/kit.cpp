#include "core/kit.h"

#include <algorithm>
#include <cstddef>

#include "core/jsmath.h"
#include "core/state.h"
#include "core/tables.h"

namespace tt
{

namespace
{
    // const fvec = s => [log2(centroid + 50) / 14, lowR, flat, conf, log2(decay + 5) / 10]   (dsp.js:647)
    std::array<double, 5> fvec (const Slice& s)
    {
        return { jsm::log2 (s.feat.centroid + 50.0) / 14.0, s.feat.lowR, s.feat.flat, s.feat.conf,
                 jsm::log2 (s.feat.decay + 5.0) / 10.0 };
    }

    // const dist = (a, b) => Math.hypot(...a.map((v, i) => v - b[i]))   (dsp.js:648)
    double dist (const std::array<double, 5>& a, const std::array<double, 5>& b)
    {
        std::array<double, 5> d {};
        for (std::size_t i = 0; i < 5; ++i)
            d[i] = a[i] - b[i];
        return jsm::hypot (std::span<const double> (d));
    }
} // namespace

// (dsp.js:650-668)
void scoreSlices (std::span<Slice> slices)
{
    std::array<std::array<double, 5>, kLanes> cen {};
    std::array<bool, kLanes> hasCen {};

    for (int n = 0; n < kLanes; ++n)
    {
        std::size_t count = 0;
        for (const Slice& s : slices)
            if (classOf (s) == n)
                ++count;
        if (count == 0)
            continue;

        std::array<double, 5> v { 0, 0, 0, 0, 0 };
        const double m = static_cast<double> (count);
        for (const Slice& s : slices)
        {
            if (classOf (s) != n)
                continue;
            const auto f = fvec (s);
            for (std::size_t i = 0; i < 5; ++i)
                v[i] += f[i] / m;                       // fvec(s).forEach((x, i) => { v[i] += x / m.length; })
        }
        cen[static_cast<std::size_t> (n)] = v;
        hasCen[static_cast<std::size_t> (n)] = true;
    }

    double maxS = 1e-9;                                 // Math.max(1e-9, ...slices.map(s => s.strength))
    for (const Slice& s : slices)
        maxS = jsMax (maxS, s.strength);

    for (Slice& s : slices)
    {
        const std::size_t n = static_cast<std::size_t> (classOf (s));
        const auto v = fvec (s);
        const double a = kLen[n][0], b = kLen[n][1], d = s.feat.dur;
        const double typ = hasCen[n] ? jsm::exp (-4.0 * dist (v, cen[n])) : 0.5;
        const double pre = s.pre == s.pre ? s.pre : 0.0;                          // (s.pre || 0)
        const double clean = 1.0 - jsMin (1.0, pre * 2.0);
        const double len = d < a ? d / a : d > b ? b / d : 1.0;
        s.fv = v;
        s.score = 0.35 * (s.strength / maxS) + 0.25 * typ + 0.25 * clean + 0.15 * len;
    }
}

// (dsp.js:671-697)
Pools pickKit (std::span<Slice> slices, int kitSize, Rng& r, const KeepKit* keep)
{
    scoreSlices (slices);

    // const cand = LANES.map(n => slices.filter(s => classOf(s) === n && !s.off))
    std::array<std::vector<int>, kLanes> cand;
    for (std::size_t i = 0; i < slices.size(); ++i)
    {
        const Slice& s = slices[i];
        if (! s.off)
            cand[static_cast<std::size_t> (classOf (s))].push_back (static_cast<int> (i));
    }

    // const q = [2, 2, 2, 1, 1].map((v, l) => Math.min(v, cand[l].length))
    constexpr int quota[kLanes] { 2, 2, 2, 1, 1 };
    std::array<int, kLanes> q {};
    int tot = 0;
    for (std::size_t l = 0; l < kLanes; ++l)
    {
        q[l] = std::min (quota[l], static_cast<int> (cand[l].size()));
        tot += q[l];
    }

    for (int pass = 0; pass < 3 && tot < kitSize; ++pass)
        for (std::size_t l = 0; l < kLanes && tot < kitSize; ++l)
            if (static_cast<int> (cand[l].size()) > q[l])
            {
                ++q[l];
                ++tot;
            }
    for (int l = kLanes - 1; l >= 0 && tot > kitSize; --l)
        while (q[static_cast<std::size_t> (l)] > 1 && tot > kitSize)
        {
            --q[static_cast<std::size_t> (l)];
            --tot;
        }
    for (int l = kLanes - 1; l >= 0 && tot > kitSize; --l)
        while (q[static_cast<std::size_t> (l)] > 0 && tot > kitSize)
        {
            --q[static_cast<std::size_t> (l)];
            --tot;
        }

    Pools out;
    for (std::size_t l = 0; l < kLanes; ++l)
    {
        if (keep != nullptr && (*keep)[l].has_value())
        {
            out[l] = *(*keep)[l];
            continue;
        }

        std::vector<int>& pick = out[l];
        for (const int id : cand[l])                    // cand[l].filter(s => s.fav).map(s => s.id)
            if (slices[static_cast<std::size_t> (id)].fav)
                pick.push_back (slices[static_cast<std::size_t> (id)].id);

        while (static_cast<int> (pick.size()) < q[l])
        {
            int best = -1;
            double bv = -1.0;
            for (const int ci : cand[l])
            {
                const Slice& s = slices[static_cast<std::size_t> (ci)];
                if (std::find (pick.begin(), pick.end(), s.id) != pick.end())
                    continue;
                double near = 0.0;
                for (const int id : pick)
                    near = jsMax (near, jsm::exp (-6.0 * dist (s.fv, slices[static_cast<std::size_t> (id)].fv)));
                const double rv = r();                  // one draw per candidate that is not picked, every round
                const double v = s.score * s.score * (0.35 + 0.65 * rv) * (1.0 - 0.7 * near);
                if (v > bv)
                {
                    bv = v;
                    best = ci;
                }
            }
            if (best < 0)
                break;
            pick.push_back (slices[static_cast<std::size_t> (best)].id);
        }
    }
    return out;
}

// (dsp.js:948-960)
std::array<Snd, kLanes> soundDice (Rng& r, double amt, const std::array<std::optional<Snd>, kLanes>* lanes)
{
    static constexpr int PITCH[] { 0, 0, 0, 0, -2, 2, -1, 1, -5, 5, -7, 7, -12 };    // dsp.js:949
    constexpr double nPitch = static_cast<double> (sizeof (PITCH) / sizeof (PITCH[0]));

    std::array<Snd, kLanes> out;
    for (std::size_t l = 0; l < kLanes; ++l)
    {
        if (lanes != nullptr && (*lanes)[l].has_value())
        {
            out[l] = *(*lanes)[l];
            continue;
        }

        const bool tups = l == 0, texture = l == 4;
        const double p = PITCH[static_cast<std::size_t> (std::floor (r() * nPitch))];
        Snd s;
        s.pitch = jsRound (p * (tups ? 0.3 : 1.0) * amt);
        s.decay = jsMax (0.15, 1.0 - r() * (texture ? 0.4 : 0.75) * amt);
        s.tone = jsRound ((r() - 0.5) * 1.6 * amt * 100.0) / 100.0;
        s.space = r() < 0.5 ? 0.0 : jsRound (r() * (tups ? 0.15 : 0.6) * amt * 100.0) / 100.0;
        out[l] = s;
    }
    return out;
}

} // namespace tt
