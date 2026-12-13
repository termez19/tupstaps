// Access to the styles: the table of a style, its curves, and "the source itself" built from a recording's rhythm.
// A literal port of proto/dsp.js:571-580. The data of the styles is tables.h. Not for the audio thread.
#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "core/tables.h"
#include "core/types.h"

namespace tt
{

// What the prototype's styleInfo returns: a style (a StyleDef without the name) or the source itself.
// skel is empty for loose and for the source. swingGrid is 16 as for every style (index.html:1447).
struct StyleInfo
{
    std::string genre;
    std::array<double, 2> bpm {};
    double swing = 0;
    int swingGrid = 16;
    std::vector<SkelVariant> skel;
    Tables base {};
    Curves curves;
    std::vector<std::string> hats;
    double rolls = 0;
};

// The style called `name`: for kSource with a rhythm, the style built from the rhythm (genre "free", bpm = the found
// one, swing 0, base of the rhythm, flat curves, hats {"free"}, rolls 0); a name that is not a style, and kSource
// without a rhythm, give loose (dsp.js:571-574).
StyleInfo styleInfo (std::string_view name, const Rhythm* rhythm);

// The chance tables of the style by lane (dsp.js:575).
Tables styleTables (std::string_view name, const Rhythm* rhythm);

// The curves of the style as editable points (dsp.js:576-580).
Curves styleCurves (std::string_view name, const Rhythm* rhythm);

} // namespace tt
