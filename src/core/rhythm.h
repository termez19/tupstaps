// The rhythm of a recording: the 16th grid that best fits its onsets and the chance tables built from them.
// A literal port of proto/dsp.js:530-569. Not for the audio thread: it allocates and runs ~360 passes.
#pragma once

#include <optional>
#include <span>

#include "core/types.h"

namespace tt
{

// The grid of 16ths (bpm 70..160 in steps of 0.25, rounded in the result) that fits the onsets of the slices that are
// not off, the fit 0..1, and the table of each lane (a histogram over the 16 steps of a bar, rotated so that the
// tups fall on strong beats and the taps on the backbeat, blended with the loose style). Nothing (null of the
// prototype) for fewer than 6 slices that are not off (dsp.js:533-569). sr is the sample rate of the recording.
std::optional<Rhythm> sourceRhythm (std::span<const Slice> slices, double sr);

} // namespace tt
