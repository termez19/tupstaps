// PanelKit: the body of the kit panel (a row per lane with its best slices, kit size).
// Prototype: proto/index.html:1191-1218, :1313-1324 (drawMini :1313). Filled by W9-A.
// Bounds (set once by Editor): 384x284 inside PanelHost (#body of the middle panel). The title and the value over it are drawn by PanelHost.
//
// Top to bottom like the page's flow: the blurb, a row of 42 px per lane (its name, the hint, "n of m", up to six mini waves 44x28 of the
// best slices of the kind, best score first), the slider "kit size". A mini is bright when its slice is in the kit (the pools of the main
// beat), dim when not, crossed out when skipped, a white dot when a favourite. Click: hear the slice (cmd::ShotSlice); double click: favourite
// (cmd::SliceFlag fav); shift-click: skip (off); alt-click: the next kind (kind). Every flag is one undo step; the slider is one for a drag.
//
// The page's content is 8 px taller than the body (the blurb takes three lines): the component grows to its content when the host sets
// the bounds, the panel itself has room for it (the body ends 12 px above the border).
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "plugin/ui/Controls.h"
#include "plugin/ui/Glow.h"
#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class PanelKit final : public UiPart
{
public:
    static constexpr int kW = 384;
    static constexpr int kMiniW = 44, kMiniH = 28, kMiniGap = 6, kMaxMinis = 6;   // canvas 44x28, flex gap 6, all.slice(0, 6)
    static constexpr int kRowH = 42;                                                // .srow
    static constexpr int kNameW = 65;                                               // 9ch of 12 px = 64.8, the minis start here
    static constexpr float kBlurbPx = 10.0f, kLineH = 14.0f;
    static constexpr int kBlurbMarginBottom = 10, kSliderMarginTop = 8;

    // A mini under the mouse: the lane, its place in the row 0..5 and the slice (an index of the cut).
    struct MiniRef
    {
        int lane = 0, k = 0, slice = 0;
        bool operator== (const MiniRef&) const = default;
    };

    explicit PanelKit (UiContext&);

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    // Where the component draws and takes the mouse, in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;

    // The slices of a lane as the page lists them: of that kind (the manual one, else the automatic), best score first (a stable
    // sort), the first six. `total` = how many there are of the kind.
    std::vector<int> bestOfLane (int lane, int* total = nullptr) const;
    // The mini in the row of the lane at its place k, in own coordinates (the canvas, without its outline).
    juce::Rectangle<int> miniRect (int lane, int k) const noexcept;
    std::optional<MiniRef> miniAt (juce::Point<float> p) const;
    // How many hits of the lane are in the kit now (pl[l].length).
    int pooled (int lane) const;
    // The text of the row: "n of m" or "n of none".
    juce::String countText (int lane) const;
    SliderRow& kitSize() noexcept { return kitSize_; }
    std::optional<MiniRef> hover() const noexcept { return hover_; }
    // What the mouse does: set the hover mini by hand (the tool shoots it; mouseMove goes through here).
    void setHover (std::optional<MiniRef> m);

    // The height of the whole content (blurb, five rows, the slider).
    int contentHeight() const;

private:
    // The strokes of one mini (the columns of the peaks), made once per cut.
    struct Mini
    {
        juce::Path path;     // 44 vertical lines at c + 0.5
        bool any = false;    // at least one column has a length
    };

    void onSnapshotChanged();
    const Mini& miniOf (int slice);
    void paintMini (juce::Graphics& g, int slice, juce::Colour hue, bool used, bool off, bool fav, bool hovered);
    int classOf (int slice) const;
    int rowsTop() const;
    void act (const MiniRef&, bool shift, bool alt);

    std::shared_ptr<const std::vector<Slice>> cutKey_;
    std::vector<std::unique_ptr<Mini>> minis_;
    std::uint64_t cutSerial_ = 0;
    GlowCache glow_ { 64 };
    std::optional<MiniRef> hover_, pressed_;
    SliderRow kitSize_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanelKit)
};

} // namespace tt::plugin::ui
