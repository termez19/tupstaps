// Playhead: the white line with a glow that runs over the stage while the loop plays (#ph, proto/index.html:59, 895-898).
// x = TL + phase * TW, the phase is PlayView::phase moved back by the output lag. It asks the Animator for frames only
// while ctx.playing(); stopped = hidden and no frames. No mouse.
// Bounds (set once by Editor): the whole stage 1240x392 (local px = the px of StageGeom.h), over the step layer.
#pragma once

#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class Playhead final : public UiPart, private Animator::Subscriber
{
public:
    static constexpr float kTop = 38.0f, kHeight = 322.0f;   // #ph: top 38px, height 322px, width 1px
    static constexpr int kGlowPad = 17;                      // how far the glow is drawn around the line

    explicit Playhead (UiContext&);
    ~Playhead() override;

    void paint (juce::Graphics&) override;

    // The left edge of the line in stage px; negative = hidden.
    float lineX() const noexcept { return x_; }
    // phase 0..1 of the loop, the lag of the output in seconds, the length of the loop in seconds (0 = unknown).
    static float xFor (float phase, float lagSeconds, double loopSeconds) noexcept;

private:
    void onFrame (double nowMs) override;
    void setPlaying (bool on);
    void update();

    float x_ = -1.0f;
    juce::Image glow_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Playhead)
};

} // namespace tt::plugin::ui
