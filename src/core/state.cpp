#include "core/state.h"

#include <algorithm>
#include <cstddef>
#include <vector>

#include "core/styles.h"

namespace tt
{

// dsp.js:631-642. The members of State already hold the defaults (bpm 92 ... tape, dirt, lanes, forced = null);
// the curves come from the style, as in the prototype.
State defaultState()
{
    State s;
    s.curves = styleCurves ("boom bap", nullptr);
    return s;
}

// dsp.js:584-587
RLane randLane (Rng& r)
{
    RLane o;
    for (int k = 0; k < kRKeys; ++k)
        for (int step = 0; step < kMaxSteps; ++step)
            o.k[static_cast<std::size_t> (k)][static_cast<std::size_t> (step)] = r();
    return o;
}

// dsp.js:589
RSet randAll (uint32_t seed)
{
    Rng r (seed);
    RSet out;
    for (int l = 0; l < kLanes; ++l)
        out[static_cast<std::size_t> (l)] = randLane (r);
    return out;
}

// dsp.js:699-705
Pools pools (std::span<const Slice> slices, const State& s)
{
    Pools out;
    const int n = static_cast<int> (slices.size());
    std::vector<char> seen (slices.size(), 0);

    for (int l = 0; l < kLanes; ++l)
    {
        std::vector<int> ids;
        std::fill (seen.begin(), seen.end(), char (0));

        // new Set((S.kit[l] || []).filter (id => slices[id]))
        for (const int id : s.kit[static_cast<std::size_t> (l)])
        {
            if (id < 0 || id >= n || seen[static_cast<std::size_t> (id)])
                continue;
            seen[static_cast<std::size_t> (id)] = 1;
            ids.push_back (id);
        }

        // slices.forEach (s => { if (s.fav && classOf (s) === name) ids.add (s.id); })
        for (const Slice& sl : slices)
        {
            if (sl.fav && classOf (sl) == l && sl.id >= 0 && sl.id < n && ! seen[static_cast<std::size_t> (sl.id)])
            {
                seen[static_cast<std::size_t> (sl.id)] = 1;
                ids.push_back (sl.id);
            }
        }

        // [...ids].map (id => slices[id]).filter (s => classOf (s) === name && ! s.off)
        std::vector<int>& dst = out[static_cast<std::size_t> (l)];
        for (const int id : ids)
        {
            const Slice& sl = slices[static_cast<std::size_t> (id)];
            if (classOf (sl) == l && ! sl.off)
                dst.push_back (id);
        }
    }
    return out;
}

} // namespace tt
