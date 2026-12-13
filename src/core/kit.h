// The kit: which hits of the source play (at most kitSize, good ones that differ from each other) and the sound dice.
// A literal port of proto/dsp.js:645-697 and :948-960. Not for the audio thread: these functions allocate.
#pragma once

#include <array>
#include <optional>
#include <span>
#include <vector>

#include "core/rng.h"
#include "core/types.h"

namespace tt
{

// keep[l] = a lane's kit that must stay (a locked lane). An empty vector is a kept empty kit, like [] in JS (truthy).
using KeepKit = std::array<std::optional<std::vector<int>>, kLanes>;

// Fills fv (5 numbers) and score of every slice (dsp.js:650-668). id of a slice is its index in `slices`.
void scoreSlices (std::span<Slice> slices);

// The kit of each lane as slice ids in the order of the choice (dsp.js:671-697). Calls scoreSlices first.
// r() is drawn for EVERY candidate that is not yet picked on every round, in the order of the ids.
Pools pickKit (std::span<Slice> slices, int kitSize, Rng& r, const KeepKit* keep = nullptr);

inline Pools pickKit (std::span<Slice> slices, const State& s, Rng& r, const KeepKit* keep = nullptr)
{
    return pickKit (slices, s.kitSize, r, keep);
}

// Per lane pitch, decay, tone and space; amt 0..1 scales how far from neutral (dsp.js:948-960).
// lanes[l] set = that lane is kept as is and no numbers are drawn for it. The number of draws per lane is 3 or 4.
std::array<Snd, kLanes> soundDice (Rng& r, double amt, const std::array<std::optional<Snd>, kLanes>* lanes = nullptr);

} // namespace tt
