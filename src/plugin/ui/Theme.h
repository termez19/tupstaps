// The look of the page (proto/index.html) for every UI component: colours, greys, the JetBrains Mono font and the
// logical frame. Message thread only.
#pragma once

#include <juce_graphics/juce_graphics.h>

namespace tt::plugin::ui
{

// Greys of the page (proto/index.html:9).
namespace grey
{
    inline const juce::Colour bg      { 0xff000000 };   // logical background
    inline const juce::Colour t1      { 0xffe6e6e6 };   // text, values, flat buttons
    inline const juce::Colour t2      { 0xff7d7d7d };
    inline const juce::Colour t3      { 0xff555555 };   // captions
    inline const juce::Colour dim     { 0xff2a2a2a };   // dim / disabled
    inline const juce::Colour line    { 0xff262626 };   // hairlines, panel border, separator
}

// The accent of the page (--c, proto/index.html:9) and the play colour (:39).
namespace accent
{
    inline const juce::Colour main { 0xff7dff00 };
    inline const juce::Colour play { 0xff00ffa2 };
}

// Mix with white like the page: each channel v + (255 - v) * k, rounded; alpha kept.
juce::Colour mixWhite (juce::Colour c, float k) noexcept;

// JetBrains Mono from the plugin's binary data. px = CSS font-size (em size, logical px); weight 100..800 on the
// variable 'wght' axis (JUCE 9 Typeface::cloneWithVariableSettings; one clone per weight, cached).
juce::Font mono (float px, int weight = 400);
juce::Typeface::Ptr monoTypeface (int weight = 400);

// The logical frame (proto/index.html:17): 1280x800. The window scales it, the aspect is kept.
namespace frame
{
    inline constexpr int w = 1280, h = 800;
    inline constexpr float aspect = 1.6f;

    inline juce::Rectangle<int> bounds() { return { 0, 0, w, h }; }
}

} // namespace tt::plugin::ui
