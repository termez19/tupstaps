// The default state, the random arrays and the kit pools: a literal port of proto/dsp.js:320, :584-589, :631-642,
// :699-705. Not for the audio thread: these functions allocate.
#pragma once

#include <cstdint>
#include <span>

#include "core/rng.h"
#include "core/types.h"

namespace tt
{

// A fresh state: the defaults of the prototype, curves = styleCurves("boom bap"), no forced steps, empty kits
// (dsp.js:631-642).
State defaultState();

// The lane of a slice: the manual class when set, else the automatic one (dsp.js:320 `sl.cls || sl.auto`).
inline int classOf (const Slice& s) noexcept
{
    return s.cls >= 0 ? s.cls : s.autoLane;
}

// The random numbers of one lane: for each key of RK in order, kMaxSteps draws, key-major (dsp.js:584-585).
RLane randLane (Rng& r);

// The random numbers of all lanes from one seed: lane, then key, then step; 5 * 9 * 64 = 2880 draws (dsp.js:589).
RSet randAll (uint32_t seed);

// The slices of each lane that the kit can play (dsp.js:699-705): first the ids of State::kit[lane] in their order
// without repeats (an id that is not a slice is skipped), then the favourites of the lane that are not there yet;
// those whose class is not the lane or that are off are dropped. Ids are indexes into `slices`.
Pools pools (std::span<const Slice> slices, const State& s);

} // namespace tt
