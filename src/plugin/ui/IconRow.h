// IconRow: the six icons (source, kit, groove, feel, sound, dirt). A tap opens the panel (ctx.setPanel), a drag up or right changes the main value, the keys 1..6.
// Prototype: proto/index.html:1060-1113 (ICONS, buildIcons, updIcons), CSS :74-85.
// Bounds (set once by Editor): page x20 y452 420x152, the top of the left panel (#icons at local x10 y8, 400 wide, two rows of 68 px).
//
// The gesture (:1080-1099): the press on an icon, a move of d = (dx - dy) px (page px) past 4 px starts the drag (one
// undo step: ctx.beginGesture), then the value is the one of the press + d / 160 of the range (Shift 5 times finer),
// clamped, rounded to the step; the tip under the icon says it (#dval). A release without a drag opens the panel.
// A double click puts the main value back to its default and says so in the message line.
#pragma once

#include <memory>

#include "plugin/ui/Controls.h"
#include "plugin/ui/Glow.h"
#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class IconRow final : public UiPart
{
public:
    // The geometry of #icons: 3 columns over 400 px, rows of 68 px, at x10 y8 of the left panel.
    static constexpr float kGridX = 10.0f, kGridY = 8.0f, kGridW = 400.0f, kCellH = 68.0f;
    static constexpr int kCols = 3, kRows = 2;
    static constexpr float kDragStart = 4.0f, kDragRange = 160.0f, kShiftFactor = 0.2f;
    static constexpr float kLevelX = 34.0f, kLevelW = 60.0f;   // .lv: left 34 px, up to 60 px wide, 4 px from the bottom

    // The main value of an icon (ICONS[].main, index.html:1062-1072).
    struct Main
    {
        double min, max, def, step;   // step 0 = continuous
    };

    explicit IconRow (UiContext&);

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    // Where the component draws and takes the mouse, in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;

    // The cell of an icon (.ic), in the coordinates of this component; and the icon under a point (-1 for none).
    static juce::Rectangle<float> cellRect (int i) noexcept;
    static int cellAt (juce::Point<float> p) noexcept;

    static const Main& mainOf (PanelId) noexcept;
    // The text the page names the icon with (ic.id: 'slice' for the kit), and the tip of a value (m.fmt).
    static const char* iconName (PanelId) noexcept;
    static juce::String valueText (PanelId, double v);
    // The value of an icon in a snapshot (m.get()).
    static double valueOf (PanelId, const UiSnapshot&) noexcept;
    // The value after a drag of d px (dx - dy) from a press at v0 (:1091-1092).
    static double dragValue (PanelId, double v0, double d, bool shift) noexcept;

    // The value the icon shows now: the drag's own while one runs (the snapshot may be a step behind), else the snapshot's.
    double shownValue (PanelId) const noexcept;
    bool dragging() const noexcept { return drag_; }
    int hoverIcon() const noexcept { return hover_; }
    const juce::String& tipText() const noexcept;

private:
    void showTip (int i, const juce::String& text);
    void hideTip();
    void postValue (PanelId, double v);

    int hover_ = -1;
    int press_ = -1;                 // the icon of the press, -1 = none
    bool drag_ = false;
    juce::Point<float> pressPos_;
    double pressValue_ = 0.0, dragValue_ = 0.0, lastPosted_ = 0.0;
    std::unique_ptr<ValueTip> tip_;
    GlowCache glow_ { 8 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IconRow)
};

} // namespace tt::plugin::ui
