#pragma once

// Everything the main view of the page holds for one state: the pattern, the five stems, the mix (index.html:330-333).
// The buffers are shared and never written after they are made, so a Products can be copied and handed to the audio
// side without copying a sample: a copy shares the stems and the mix with the original.

#include <memory>
#include <span>
#include <vector>

#include "core/render.h"
#include "core/types.h"

namespace tt
{

using Buffer = std::shared_ptr<const std::vector<float>>;

struct Products
{
    Pattern pat;
    std::shared_ptr<const Stems> stems;  // renderStems of pat, S and the slices
    Buffer mix;                          // mix(stems, S, sr, noRoom = fast).out
    double peak = 0;                     // mix().peak
    Pools pools;
    bool fast = false;                   // the mix has no room (reverb) yet
};

// view(Rx, fast) of the page (index.html:330-333): pools, buildPattern, renderStems, mix (noRoom = fast).
// rhythm: the rhythm of the source or null (tables() of the page, index.html:329).
Products computeProducts (const State& S, const RSet& R, std::span<const Slice> slices, const Rhythm* rhythm, double sr,
                          bool fast);

// Only the mix again: the path dirtyM of the page (index.html:345). The stems and the pattern stay as they are.
void remix (Products& P, const State& S, double sr, bool fast);

// fullQuality (index.html:356-359): a fast mix becomes the full one, nothing happens if it is full already.
void fullQuality (Products& P, const State& S, double sr);

} // namespace tt
