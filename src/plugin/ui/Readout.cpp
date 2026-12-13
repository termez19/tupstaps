#include "plugin/ui/Readout.h"

#include "plugin/ui/Controls.h"
#include "plugin/ui/Theme.h"

namespace tt::plugin::ui
{

Readout::Readout (UiContext& c) : UiPart (c)
{
    setInterceptsMouseClicks (false, false);
    subs += ctx.onReadout.connect ([this] { repaint(); });
}

juce::String Readout::text() const
{
    juce::String s;
    for (const auto& run : ctx.readout())
        s << run.text;
    return s;
}

void Readout::paint (juce::Graphics& g)
{
    const RichText& runs = ctx.readout();
    int chars = 0;
    for (const auto& run : runs)
        chars += run.text.length();
    if (chars == 0)
        return;

    g.setFont (mono (kFontPx));
    float x = static_cast<float> (getWidth()) - kRight - monoWidth (chars, kFontPx);
    for (const auto& run : runs)
    {
        const float w = monoWidth (run.text.length(), kFontPx);
        g.setColour (run.colour);
        g.drawText (run.text, juce::Rectangle<float> (x, kTop, w + 2.0f, kFontPx), juce::Justification::centredLeft, false);
        x += w;
    }
}

} // namespace tt::plugin::ui
