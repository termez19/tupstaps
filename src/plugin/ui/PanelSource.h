// PanelSource: the body of the source panel (the wave of the source with its cuts, the counts, load a file, the demos, sensitivity).
// Prototype: proto/index.html:1158-1190, :1292-1312, :1516-1527, :1591-1603. Filled by W7-C.
// Bounds (set once by Editor): 384x284 inside PanelHost (#body of the middle panel). The title and the value over it are drawn by PanelHost.
//
// Top to bottom like the page's flow: the blurb, the wave 384x92 (outline 1 px #1c1c1c), the line of info (the counts of the
// kinds, or the hit under the mouse), the three buttons, the sensitivity slider. Click on the wave: hear the slice
// (cmd::ShotSlice); alt-click: the next kind (cmd::SliceFlag kindSource).
//
// The snapshot has no samples of the source, so the wave is made once per cut with EngineApi::edit (Recalc::none, no undo
// step): 384 columns of the peak of every 2nd sample (the page's drawSource) and the length of the source.
#pragma once

#include <memory>
#include <mutex>
#include <vector>

#include "plugin/ui/Controls.h"
#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class PanelSource final : public UiPart
{
public:
    static constexpr int kW = 384, kH = 92;          // the canvas of the wave
    static constexpr float kBlurbPx = 10.0f, kLineH = 14.0f;
    static constexpr int kInfoMargin = 8, kInfoMarginBottom = 6, kBlurbMarginBottom = 10;

    explicit PanelSource (UiContext&);

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    // Where the component draws and takes the mouse, in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;

    // The wave of the page: where it sits (its own coordinates) and which slice is at an x of the canvas (-1 for none).
    juce::Rectangle<int> waveRect() const noexcept;
    int sliceAt (float x) const;
    int hoverSlice() const noexcept { return hov_; }

    // The line of text under the wave: the hit under the mouse or the counts of the kinds, as runs of colour.
    RichText infoText() const;
    // The lines of a text of runs on a column of `cols` chars (white-space normal on a monospace font); used by the layout.
    static std::vector<RichText> wrapRuns (const RichText&, int cols);

    // The columns of the wave and the source length, once they are ready (false until the first edit has run).
    bool waveReady() const;

    ChipRow& buttons() noexcept { return buttons_; }
    SliderRow& sensitivity() noexcept { return sens_; }

private:
    struct Wave
    {
        std::mutex m;
        std::vector<float> cols;
        int n = 0;                    // samples of the source
        std::uint64_t seq = 0;        // the request this wave answers
    };

    void onSnapshotChanged();
    void requestWave();
    void relayout();
    int slicesCount() const;
    int classOfSlice (int i) const;
    void setHover (int i);
    void pickFile();

    std::shared_ptr<Wave> wave_ = std::make_shared<Wave>();
    std::shared_ptr<const std::vector<Slice>> cutKey_;   // the cut the wave was asked for
    std::uint64_t seq_ = 0;
    int hov_ = -1;
    bool pressLeft_ = false;
    int waveY_ = 0, infoY_ = 0;
    std::unique_ptr<juce::FileChooser> chooser_;

    ChipRow buttons_;
    SliderRow sens_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanelSource)
};

} // namespace tt::plugin::ui
