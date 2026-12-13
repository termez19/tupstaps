// The heart of the groove: one decision per lane and step, then the hits with their time, slice and tape moves.
// A literal port of proto/dsp.js:707-837 (buildPattern and thump); the numbers match the reference
// (ref/docs/pattern.md). Not for the audio thread: buildPattern allocates.
#pragma once

#include <span>

#include "core/types.h"

namespace tt
{

// The pattern of state S with the random numbers R, the kit pools pl (ids of slices by lane) and the chance tables
// tb of the style (styleTables (S.style, rhythm)) (dsp.js:714-820).
//
// The rule of a step, in order: a step of a part of the hat line on its own grid, a forced step, the anchor of the
// style (the skeleton, or the hat line on the percs lane), the repeat of the bar before, the table. On the percs
// lane a fired roll of the hat figure replaces the steps it covers with its own notes (Hit::roll, Hit::of); the
// notes of a grid part are hits with Hit::sub. Hit::slice is the id of the slice, -1 when the pool is empty.
//
// steps = S.bars * 16; the prototype has bars 1, 2 or 4. The random numbers and the forced grid hold kMaxSteps
// steps, so steps is kept inside 0..kMaxSteps here (the prototype would read past its arrays).
Pattern buildPattern (const State& S, const RSet& R, const Pools& pl, const Tables& tb);

// How hard one hit thumps, 0..1: the low end of its slice as it is played, times how loud it comes out, times
// where it falls in the bar (dsp.js:828-837). 0 for a hit without a slice (or with an id that is not in `slices`),
// a reversed hit, a note of a roll or of a grid part, and a muted lane. `slices` is indexed by Slice::id.
double thump (const Hit& h, int lane, const State& S, std::span<const Slice> slices);

} // namespace tt
