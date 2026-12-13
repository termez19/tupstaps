// PanelDirt: the body of the dirt panel (how much, and the character: soft, hard or fold).
// Prototype: proto/index.html:1272-1279. Filled by W8-C.
// Bounds (set once by Editor): 384x284 inside PanelHost (#body of the middle panel). The title and the value over it are drawn by PanelHost.
//
// The plugin keeps the three characters of the prototype, so the page's closing remark about the badoom characters is left out.
#pragma once

#include "plugin/ui/Controls.h"
#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class PanelDirt final : public UiPart
{
public:
    static constexpr float kBlurbPx = 10.0f, kLineH = 14.0f;
    static constexpr int kBlurbMarginBottom = 10;

    explicit PanelDirt (UiContext&);

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;

    // Where the component draws and takes the mouse, in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;

    SliderRow& amount() noexcept { return amount_; }
    ChipRow& character() noexcept { return character_; }
    static const juce::String& blurb();

private:
    void onSnapshotChanged();
    void layoutAll();

    SliderRow amount_;
    ChipRow character_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanelDirt)
};

} // namespace tt::plugin::ui
