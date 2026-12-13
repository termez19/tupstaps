#include "core/styles.h"

namespace tt
{

namespace
{
    Curves curvesOf (const StyleCurves& c)
    {
        Curves out;
        out.density = c.density;
        out.offbeat = c.offbeat;
        out.repeat = c.repeat;
        return out;
    }

    StyleInfo infoOf (const StyleDef& d)
    {
        StyleInfo i;
        i.genre = d.genre;
        i.bpm = d.bpm;
        i.swing = d.swing;
        i.swingGrid = d.swingGrid;
        i.skel = d.skel;
        i.base = d.base;
        i.curves = curvesOf (d.curves);
        i.hats = d.hats;
        i.rolls = d.rolls;
        return i;
    }
}

// dsp.js:571-574
StyleInfo styleInfo (std::string_view name, const Rhythm* rhythm)
{
    if (name == kSource && rhythm != nullptr)
    {
        StyleInfo i;
        i.genre = "free";
        i.bpm = { static_cast<double> (rhythm->bpm), static_cast<double> (rhythm->bpm) };
        i.swing = 0;
        i.base = rhythm->base;
        i.curves = curvesOf (sourceCurves());
        i.hats = { "free" };
        i.rolls = 0;
        return i;
    }
    if (const StyleDef* d = findStyle (name))
        return infoOf (*d);
    return infoOf (*findStyle ("loose"));   // STYLES.loose
}

// dsp.js:575
Tables styleTables (std::string_view name, const Rhythm* rhythm)
{
    return styleInfo (name, rhythm).base;
}

// dsp.js:576-580
Curves styleCurves (std::string_view name, const Rhythm* rhythm)
{
    return styleInfo (name, rhythm).curves;
}

} // namespace tt
