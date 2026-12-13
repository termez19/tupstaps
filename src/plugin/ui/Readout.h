// Readout: the line of text at the top right of the stage (#readout, proto/index.html:57-58, 206). It shows what
// ctx.setReadout() gave: parts in their colours, set against the right edge. No mouse.
// Bounds (set once by Editor): stage x620 y0 620x36; the text ends 20 px before the right edge, its top is at y12.
#pragma once

#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class Readout final : public UiPart
{
public:
    static constexpr float kFontPx = 11.0f, kRight = 20.0f, kTop = 12.0f;

    explicit Readout (UiContext&);

    void paint (juce::Graphics&) override;

    // All the parts in one string (tests).
    juce::String text() const;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Readout)
};

} // namespace tt::plugin::ui
