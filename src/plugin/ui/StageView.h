// StageView: the base picture of the stage (grid, wave of the beat, five lanes with their hits, the axis with the bars).
// Prototype: proto/index.html:424-574 (drawBase :432-518, drawWave :540-574). The three curves are CurveLayer (W8-A),
// the steps' clicks StepLayer (W9-A), the playhead Playhead: this layer takes no clicks of its own.
// Bounds (set once by Editor): the whole stage 1240x392, the bottom layer (local px = the px of StageGeom.h).
//
// The wave and the glow of the hits are baked into images once per snapshot (and per window scale): the page blurs
// canvases (filter blur, shadowBlur), here the blur is the box blur of Glow.h. A paint without a new snapshot only draws.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/render.h"
#include "plugin/ui/Glow.h"
#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

// The wave of the mix (drawWave, proto/index.html:540-574), the pure parts.
namespace stagewave
{
    // One column of the wave: how high it is (0..about 1) and which lane has the most in it (-1 = none, a silent column).
    struct Column
    {
        float amp = 0.0f;
        int dom = -1;
    };

    // The gain of every lane as the page's laneGain: 0 when muted, else 10^(db/20) (index.html:427).
    std::array<double, tt::kLanes> laneGains (const tt::State&);

    // The lane with the biggest peak of stem * gain over the samples [i0, i1) (every second sample, :552-557); the first
    // lane wins a tie, -1 when every product is zero.
    int dominantLane (const tt::Stems& stems, const std::array<double, tt::kLanes>& gains, std::size_t i0, std::size_t i1) noexcept;

    // The `cols` columns of the mix (:545-560): amp = (peak / 0.89)^0.9, dom = dominantLane over the column's samples.
    std::vector<Column> columns (std::span<const float> mix, const tt::Stems& stems, const std::array<double, tt::kLanes>& gains, int cols);

    // The baked wave: both passes, then the glow added (the page's 'lighter' blends: blur 10 at 0.7, blur 3 at 0.55, the
    // sharp one; the blur 10 only when !fast). `dest` = where the image goes in stage px (it has a margin for the glow).
    struct Baked
    {
        juce::Image image;
        juce::Rectangle<float> dest;
    };
    Baked bake (const std::vector<Column>& columns, bool fast, float scale);
}

class StageView final : public UiPart
{
public:
    explicit StageView (UiContext&);

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;

    // Where the component draws and takes the mouse, in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;

    // How many times the images were baked (the wave and the hit glow count as one bake); for tests.
    int bakeCount() const noexcept { return bakes_; }

private:
    void ensureBaked (float scale);

    stagewave::Baked wave_;
    stagewave::Baked hitGlow_;
    CacheBytesToken waveBytes_, glowBytes_;
    std::uint64_t bakedGeneration_ = 0;
    int bakedScaleMilli_ = 0;
    bool hasBaked_ = false;
    int bakes_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StageView)
};

} // namespace tt::plugin::ui
