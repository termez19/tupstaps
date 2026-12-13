// PanelFeel: the body of the feel panel (tempo, tight, swing, swing on 16ths or 8ths, bars, tempo follows the style or is locked).
// Prototype: proto/index.html:1243-1254. Filled by W8-C.
// Bounds (set once by Editor): 384x284 inside PanelHost (#body of the middle panel). The title and the value over it are drawn by PanelHost.
//
// While the host leads the tempo (UiSnapshot::hostTempo) the tempo row only shows it: the number is the host's as it is (it
// may be outside 60..180), the fill stands at the nearest end, the row takes no mouse and sends nothing, the chips of the
// tempo are off.
#pragma once

#include "plugin/ui/Controls.h"
#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class PanelFeel final : public UiPart
{
public:
    static constexpr float kBlurbPx = 10.0f, kLineH = 14.0f;
    static constexpr int kBlurbMarginBottom = 10;

    explicit PanelFeel (UiContext&);

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;

    // Where the component draws and takes the mouse, in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;

    SliderRow& tempo() noexcept { return tempo_; }
    SliderRow& tight() noexcept { return tight_; }
    SliderRow& swing() noexcept { return swing_; }
    ChipRow& swingOn() noexcept { return swingOn_; }
    ChipRow& bars() noexcept { return bars_; }
    ChipRow& tempoMode() noexcept { return tempoMode_; }

    // The text of the tempo row while the host leads: the number as it is, " bpm" when it fits the column.
    static juce::String hostTempoText (double bpm);
    static const juce::String& blurb();

private:
    void onSnapshotChanged();
    void layoutAll();

    SliderRow tempo_, tight_, swing_;
    ChipRow swingOn_, bars_, tempoMode_;
    int rowsY_ = 0;
    bool tempoDragging_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanelFeel)
};

} // namespace tt::plugin::ui
