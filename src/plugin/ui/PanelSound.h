// PanelSound: the body of the sound panel (the lane to shape: pitch, decay, tone, space; the tape for the whole beat and its lanes).
// Prototype: proto/index.html:1255-1271. Filled by W8-C.
// Bounds (set once by Editor): 384x284 inside PanelHost (#body of the middle panel). The title and the value over it are drawn by PanelHost.
//
// The lane chips pick the lane of the panel (UiContext::setSoundLane); the four sliders under them and the chips are in the hue of that
// lane, so there is one set of them per lane and only the set of the chosen lane is shown. Under the hairline: tape amount, reverse, stutter, pitch spread (pink) and the chips
// "tape on" for the lanes.
#pragma once

#include <array>
#include <memory>

#include "plugin/ui/Controls.h"
#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class PanelSound final : public UiPart
{
public:
    explicit PanelSound (UiContext&);

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;

    // Where the component draws and takes the mouse, in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;

    // The controls of the lane the panel shows now (ctx.ui().soundLane).
    ChipRow& lane() noexcept { return *cur().chips; }
    SliderRow& pitch() noexcept { return *cur().pitch; }
    SliderRow& decay() noexcept { return *cur().decay; }
    SliderRow& tone() noexcept { return *cur().tone; }
    SliderRow& space() noexcept { return *cur().space; }
    SliderRow& tape() noexcept { return tape_; }
    SliderRow& reverse() noexcept { return reverse_; }
    SliderRow& stutter() noexcept { return stutter_; }
    SliderRow& pitchSpread() noexcept { return spread_; }
    ChipRow& tapeOn() noexcept { return tapeOn_; }

    // The label of the tone slider and the others (the page's fmt), exposed for tests.
    static juce::String pitchText (double v);
    static juce::String toneText (double v);

private:
    void onSnapshotChanged();
    struct LaneSet   // the chips and the four sliders in the hue of one lane
    {
        std::unique_ptr<ChipRow> chips;
        std::unique_ptr<SliderRow> pitch, decay, tone, space;
    };
    LaneSet& cur() noexcept { return sets_[static_cast<std::size_t> (ctx.ui().soundLane)]; }
    void buildSet (int lane);
    void layoutAll();
    void showLane();

    std::array<LaneSet, 5> sets_;
    SliderRow tape_, reverse_, stutter_, spread_;
    ChipRow tapeOn_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanelSound)
};

} // namespace tt::plugin::ui
