// The kit map (which pad plays which slice, with its note and file name), the pattern as MIDI notes and the .mid file.
// A literal port of proto/dsp.js:1104-1169. Not for the audio thread: these functions allocate.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/types.h"

namespace tt
{

// Note name, 36 = C1 (dsp.js:1106). 0 is C-2.
std::string noteName (int n);

enum class KitMode { Pads, Gm };

struct KitPad
{
    int slice = 0;          // slice id
    int lane = 0;
    int idx = 0;            // the pad's number from 0, in the order of the pools
    int note = 0;
    std::string name;       // "01 tups kick C1.wav"
};

// (dsp.js:1109-1119). pads: notes 36 + idx. gm: the General MIDI table of the lane; when a lane has more slices
// than notes, or a note is taken, the first free note from 60 up.
std::vector<KitPad> kitMap (const Pools& pools, KitMode mode);

struct MidiNote
{
    int tick = 0, len = 0, note = 0, vel = 0, lane = 0, s = 0;
};

struct MidiNotes
{
    std::vector<MidiNote> notes;
    int ppq = 480;
    int total = 0;          // steps * ppq / 4: the loop's end in ticks
};

// One note per hit on its kit pad's note (dsp.js:1124-1149). ppq 0 means the default 480 (JS `ppq || 480`).
// A ppq that is not a multiple of 4 is not supported (total is an integer here).
MidiNotes midiNotes (const Pattern& pat, const std::vector<KitPad>& kit, int ppq = 480);

// A standard MIDI file, type 0, the drum channel (dsp.js:1153-1169). name is UTF-8; empty gives "tupstaps".
// Each character is written as its first UTF-16 unit & 127, at most 100 of them, as the prototype does.
std::vector<uint8_t> midiFile (const MidiNotes& m, double bpm, std::string_view name);

} // namespace tt
