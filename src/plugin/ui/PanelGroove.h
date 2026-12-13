// PanelGroove: the body of the groove panel (genre, style, hats, rolls, the shapes of the curves, busy per lane).
// Prototype: proto/index.html:1219-1242. Filled by W8-C.
// Bounds (set once by Editor): 384x284 inside PanelHost (#body of the middle panel). The title and the value over it are drawn by PanelHost.
//
// Top to bottom like the page: the chips of the genre; the style row (the chosen style and "N styles", a click opens a list of
// the styles of the genre with their tempo, the source itself in it is off without the rhythm of the source); the row of the
// hats "< figure >" with the button "free steps" on the right, the slider rolls, a row of shapes for each of the three curves,
// five sliders "<lane> busy". The list of styles is a child of the panel drawn over the rows below the style row; Esc or a
// press anywhere else closes it.
#pragma once

#include <memory>
#include <vector>

#include "plugin/ui/Controls.h"
#include "plugin/ui/StylePicker.h"
#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class PanelGroove final : public UiPart
{
public:
    // .crow: the name of the curve (9ch at the 12 px of the body) and the buttons of the shapes, 24 px with a hairline under it.
    class ShapeRow final : public juce::Component
    {
    public:
        static constexpr int kHeight = 24;
        static constexpr float kNamePx = 11.0f, kShapePx = 10.0f, kNameColW = 64.8f, kGap = 12.0f;
        static const std::vector<juce::String>& shapes();   // flat, rise, fall, arc, break, steps (SHAPES, :1149)

        ShapeRow (CurveId id, juce::Colour colour);

        // Where each shape button is, in the coordinates of the row; the mouse uses the same rects.
        static std::vector<juce::Rectangle<float>> buttonRects();
        int shapeAt (juce::Point<float> p) const;   // -1 for none

        CurveId curve() const noexcept { return id_; }
        std::function<void (const juce::String& shape)> onPick;

        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        CurveId id_;
        juce::Colour colour_;
        int hover_ = -1;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShapeRow)
    };

    // .tbtn: a flat text button in t2, t1 on hover (the "free steps").
    class TextLink final : public juce::Component
    {
    public:
        explicit TextLink (juce::String text);
        int preferredWidth() const;
        std::function<void()> onClick;

        void paint (juce::Graphics&) override;
        void mouseEnter (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        juce::String text_;
        bool hover_ = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TextLink)
    };

    explicit PanelGroove (UiContext&);
    ~PanelGroove() override;

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    void visibilityChanged() override;
    bool hitTest (int x, int y) override;

    // Where the component draws and takes the mouse, in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;

    ChipRow& genre() noexcept { return *genre_; }
    StylePicker& style() noexcept { return style_; }
    StyleList& styleList() noexcept { return styleList_; }
    bool stylesOpen() const noexcept { return styleList_.isVisible(); }
    // Opens or closes the list of styles (opening lays it over the rows below and listens to presses elsewhere).
    void setStylesOpen (bool open);
    // A press somewhere in the editor (a global mouse listener calls it): anything but the style row and the list closes the list.
    void pressOutside (juce::Component* where);
    ChipRow& hats() noexcept { return *hats_; }
    TextLink& freeSteps() noexcept { return freeSteps_; }
    SliderRow& rolls() noexcept { return rolls_; }
    ShapeRow& shapeRow (CurveId id) noexcept { return *shapeRows_[static_cast<std::size_t> (id)]; }
    SliderRow& busy (int lane) noexcept { return *busy_[static_cast<std::size_t> (lane)]; }

    // The genre of the style in the snapshot (genreOf, :1454).
    static juce::String genreOf (const UiSnapshot&);
    // The name of the next hat figure in the direction d (-1 or 1), as the engine takes it (HATS has 'free' first).
    static juce::String hatAfter (const juce::String& hat, int d);

private:
    void onSnapshotChanged();
    void buildStyleList (const juce::String& genre, bool hasRhythm);
    void buildHatChips (const juce::String& hat);
    void layoutAll();

    struct OutsideListener final : juce::MouseListener
    {
        explicit OutsideListener (PanelGroove& o) : owner (o) {}
        void mouseDown (const juce::MouseEvent& e) override { owner.pressOutside (e.eventComponent); }
        PanelGroove& owner;
    };

    std::unique_ptr<ChipRow> genre_, hats_;
    StylePicker style_;
    StyleList styleList_;
    OutsideListener outside_ { *this };
    TextLink freeSteps_;
    SliderRow rolls_;
    std::vector<std::unique_ptr<ShapeRow>> shapeRows_;
    std::vector<std::unique_ptr<SliderRow>> busy_;
    juce::String styleGenre_, hatShown_;
    bool styleRhythm_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanelGroove)
};

} // namespace tt::plugin::ui
