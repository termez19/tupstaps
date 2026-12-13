// PanelHost: the middle panel (#pM, proto/index.html:65, 215-218). It draws the title of the open panel in the colour
// of its icon and the value on the right (PANELS[].title and .val(), index.html:1159-1273), and shows one of the six
// panel bodies by ctx.ui().panel. A change of the panel fades the new body in over 170 ms while it rises 4 px
// (openPanel, index.html:1281); with reduced motion it is there at once.
// Bounds (set once by Editor): page x454 y452 420x336. A body gets x18 y40 384x284 (#body).
#pragma once

#include <array>
#include <memory>

#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class PanelHost final : public UiPart, private Animator::Subscriber
{
public:
    static constexpr int kBodyX = 18, kBodyY = 40, kBodyW = 384, kBodyH = 284;
    static constexpr double kSwapMs = 170.0;
    static constexpr float kRise = 4.0f;

    explicit PanelHost (UiContext&);
    ~PanelHost() override;

    // Goes to the open panel.
    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;

    UiPart& panel (PanelId id) noexcept { return *panels_[static_cast<std::size_t> (id)]; }
    PanelId shown() const noexcept { return shown_; }
    bool animating() const noexcept { return animating_; }

    // The value on the right of the title: PANELS[panel].val() of the page.
    RichText valueText() const;

private:
    void onFrame (double nowMs) override;
    void show (PanelId id, bool animate);
    void place (float progress);   // 0 = the start of the swap, 1 = in place

    std::array<std::unique_ptr<UiPart>, kPanelCount> panels_;
    PanelId shown_ = PanelId::groove;
    bool animating_ = false;
    double swapAtMs_ = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanelHost)
};

} // namespace tt::plugin::ui
