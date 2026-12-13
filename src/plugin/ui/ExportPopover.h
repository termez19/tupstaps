// ExportPopover: the export popover (four tiles to click or to drag out of the window). The editor shows it while ctx.ui().exportOpen.
// The logo and the key O (TopBar) toggle it; a press outside, Escape and the same toggle close it.
// Prototype: proto/index.html:126-137, :960-1057.
// Bounds (set once by Editor): the whole frame 1280x800, over the help. The box is at x20 y40 (#xpop), 478x92: padding 6,
// four tiles 112x46 with a gap of 6, then the hint line.
//
// A drag of a tile out of the window (more than 4 px with the button down) makes the files in a temporary folder
// (ExportService) and hands them to the system (performExternalDragDropOfFiles): the stems and the kit loose, unless
// kDragAsZip. A click asks where to save and writes ONE file: the wav, the .zip of the stems, the .zip of the kit with
// its .mid, the .mid. No source (ctx.snap().exportPlan is null): the tiles are off and the hint says "drop a sound first".
#pragma once

#include <array>
#include <memory>

#include "plugin/ExportService.h"
#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class ExportPopover final : public UiPart, public juce::TooltipClient, private Animator::Subscriber
{
public:
    static constexpr int kTiles = 4;
    static constexpr int kTileW = 112, kTileH = 46, kGap = 6, kPad = 6;
    static constexpr int kDragPx = 4;
    static constexpr double kFadeMs = 140.0;   // el.animate (:1048)

    explicit ExportPopover (UiContext&);
    ~ExportPopover() override;

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void visibilityChanged() override;

    // Where the component draws and takes the mouse, in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;
    // Tile i (0 wav, 1 stems, 2 kit, 3 midi) in the component's coordinates.
    juce::Rectangle<int> tileRect (int i) const noexcept;
    int tileAt (int x, int y) const noexcept;   // -1 = none

    // The title of the tile under the mouse (TooltipClient).
    juce::String getTooltip() override;

    // ---- what the popover says, for the tests and the states ----
    static const char* tileId (int i) noexcept;       // wav, stems, kit, midi
    static juce::Colour tileColour (int i) noexcept;  // #ff0000, #ffe600, #ff9000, #00e1ff
    static const char* tileTip (int i) noexcept;      // the page's title="..." of the tile
    static ExportKind tileKind (int i) noexcept;
    bool tileEnabled() const noexcept;                // there is a source (the same for the four)
    juce::String tileSub (int i) const;               // "4 bars . 6.81 s", "5 lanes", "8 hits + mid", "102 notes"; empty without a source
    juce::String tileFile (int i) const;              // the name of the file a click saves (the hint on hover)
    juce::String hintText() const;                    // the hint line now
    static const char* defaultHint() noexcept;        // "drag into the daw or click to save"
    static const char* noSourceHint() noexcept;       // "drop a sound first"

    int hovered() const noexcept { return hover_; }
    void hover (int tile);                            // the mouse over a tile (-1 = none); what mouseMove does
    int dragging() const noexcept { return dragging_; }   // the tile whose files are on their way (the page's .drag)
    float opacity() const noexcept { return alpha_; }     // 1 at rest, 0..1 while the popover fades in

    // The drag of a tile, as the mouse does it after 4 px. false: no source, nothing to give, or the system did not start it.
    bool startDrag (int tile);
    // The click: writes the one file of the tile to `target` and says so in the message line (the chooser calls this).
    bool saveTile (int tile, const juce::File& target);
    // The click: the chooser.
    void clickTile (int tile);
    // The press outside the popover (a global mouse listener calls it); the logo is no outside (it toggles itself).
    void pressOutside (juce::Component* where);

    ExportService& service() noexcept { return service_; }

private:
    struct OutsideListener final : juce::MouseListener
    {
        explicit OutsideListener (ExportPopover& o) : owner (o) {}
        void mouseDown (const juce::MouseEvent& e) override { owner.pressOutside (e.eventComponent); }
        ExportPopover& owner;
    };

    void onFrame (double nowMs) override;
    const ExportPlan* plan() const noexcept { return ctx.snap().exportPlan.get(); }
    void paintTile (juce::Graphics&, int i) const;
    void paintIcon (juce::Graphics&, int i, juce::Rectangle<float> box, juce::Colour c) const;

    ExportService service_;
    OutsideListener outside_ { *this };
    std::unique_ptr<juce::FileChooser> chooser_;
    int hover_ = -1;
    int pressed_ = -1;
    int dragging_ = -1;
    bool fading_ = false;
    double fadeStart_ = 0.0;
    float alpha_ = 1.0f;
    float dy_ = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ExportPopover)
};

} // namespace tt::plugin::ui
