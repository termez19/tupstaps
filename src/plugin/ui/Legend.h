// Legend: the legend of the stage (the three curves to choose with ctx.setCurve, the snap modes with ctx.setSnap).
// Prototype: proto/index.html:44-56 (the css of #legend), :657-664 (buildLegend). One line at stage x20 y12, 11 px type:
//   density how many hits . offbeat how far off the grid . repeat how much each bar echoes the last | snap off bar beat 16th
// The chosen curve and the chosen snap mode light up in their colour with a glow.
// Bounds (set by Editor): stage x0 y0 800x36. The line is wider than 800 px (it ends near x860), so the component widens
// itself in resized() to kWidth; the editor's rect is only where it starts.
#pragma once

#include <array>
#include <vector>

#include "plugin/ui/UiContext.h"
#include "plugin/ui/Controls.h"

namespace tt::plugin::ui
{

class Legend final : public UiPart
{
public:
    static constexpr float kFontPx = 11.0f, kX = 20.0f, kTop = 12.0f;
    static constexpr int kWidth = 880;      // the line plus a margin

    explicit Legend (UiContext&);

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    // Where the line is, in the component's own coordinates (the stage px of the page).
    juce::Rectangle<int> zone() const noexcept;

    // The three curve buttons (name and blurb) and the four snap chips, in own coordinates: the rects the mouse uses.
    juce::Rectangle<float> curveRect (CurveId) const noexcept;
    juce::Rectangle<float> snapRect (int index) const noexcept;       // 0..3 = off, bar, beat, 16th
    juce::Rectangle<float> snapGroupRect() const noexcept;            // the border and the word snap and the chips

    // What a click on a point of the line does: -1 none, 0..2 a curve, 3..6 a snap mode.
    int itemAt (juce::Point<float>) const noexcept;

private:
    struct Layout
    {
        std::array<juce::Rectangle<float>, 3> curve;
        std::array<float, 3> blurbX {};
        std::array<juce::Rectangle<float>, 4> snap;
        float snapWordX = 0, borderX = 0, sepX[2] {};
        float right = 0;
    };
    static const Layout& layout() noexcept;

    int hover_ = -1;
    TextGlow glow_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Legend)
};

} // namespace tt::plugin::ui
