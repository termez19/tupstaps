// Render: hits into stems, tape effects, tilt, room, mix with dirt, stems for export, one kit hit.
// A literal port of proto/dsp.js:839-945 and :1070-1099 (the stem cache of renderStems is a UI optimisation and is
// not ported). Buffers are float as in the Float32Array, running sums are double. Not for the audio thread:
// these functions allocate. Numbers match the reference within the audio tolerance (ref/docs/render.md).
#pragma once

#include <array>
#include <span>
#include <vector>

#include "core/types.h"

namespace tt
{

// One float buffer per lane, all of the loop's length N.
using Stems = std::array<std::vector<float>, kLanes>;

struct MixResult
{
    std::vector<float> out;
    double peak = 0;  // min(pk, 0.89), pk = the peak before the static gain
};

struct LaneStemsResult
{
    Stems stems;
    double gain = 1;  // the one static gain applied to every stem
};

// Adds one hit into the ring `out` starting at `start` (wraps both ways): linear interpolation, `pos | 0`, each +=
// rounded to float, a fade-out at the end (dsp.js:839-850). maxLen is a double (1e9 = no limit). fade 0 means not
// given (JS `fade || 240`).
void playInto (std::span<float> out, std::span<const float> data, double rate, double start, double maxLen, double g,
               double fade = 0);

// One stem per lane (dsp.js:854-881, no cache). slices are indexed by Hit.slice (id == index); a hit whose slice
// is -1 is skipped, as `hits.filter(h => h.slice)`. Length of every stem: max(1, round(dur * sr)).
Stems renderStems (const Pattern& pat, double sr, const State& S, std::span<const Slice> slices);

// tone: below 0 darker (700 Hz one-pole low-pass), above 0 brighter; in place, two passes (dsp.js:884-891).
void tilt (std::span<float> x, double t, double sr);

// The room of the sends: 6 combs and 3 all-passes, run twice so the tail wraps (dsp.js:894-919).
std::vector<float> room (std::span<const float> x, double sr);

// The mix of the stems (dsp.js:921-945). noRoom = the fast mix without the reverb. sr 0 means 48000 as in JS.
MixResult mix (const Stems& stems, const State& S, double sr, bool noRoom);

// The stems as they sit in the mix before the dirt, for export (dsp.js:1070-1089).
LaneStemsResult laneStems (const Stems& stems, const State& S, double sr);

// One kit hit as a one-shot with the lane's sound (pitch, decay, tone) (dsp.js:1092-1099). A default Snd is NEUTRAL.
std::vector<float> renderHit (const Slice& sl, const Snd& sn, double sr);

}  // namespace tt
