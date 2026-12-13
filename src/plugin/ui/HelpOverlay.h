// HelpOverlay: the help box (the list of gestures). The editor shows it while ctx.ui().helpOpen. The key ? toggles it, Escape closes it.
// Prototype: proto/index.html:170-251, :1493-1494, :1620-1621. Filled by W7-B.
// Bounds (set once by Editor): the whole frame 1280x800, over the panels. The box is at x240 y90, 800 wide (its height is the text's).
// Only the box takes the mouse (the page's #help is that box); a click on it closes it ("click anywhere to close").
#pragma once

#include <vector>

#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class HelpOverlay final : public UiPart
{
public:
    static constexpr int kBoxX = 240, kBoxY = 90, kBoxW = 800;
    static constexpr int kPadX = 26, kPadY = 22;
    static constexpr float kLinePx = 18.0f;           // line-height
    static constexpr float kDtCh = 22.0f;             // grid-template-columns: 22ch 1fr

    // One row of the list: the term and what it says, cut into lines for the width of its column.
    struct Row
    {
        std::vector<juce::String> dt, dd;
    };

    explicit HelpOverlay (UiContext&);

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseUp (const juce::MouseEvent&) override;

    // Where the component draws and takes the mouse (the box, without its 1 px outline), in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;

    // The page's text.
    static const char* title() noexcept;               // the h3
    static const char* hint() noexcept;                // the line at the bottom
    static int rowCount() noexcept;
    static const char* term (int row) noexcept;        // the dt of a row
    static const char* text (int row) noexcept;        // the dd of a row
    // The text cut into lines of at most `chars` chars at the blanks (CSS wrapping of a monospace text).
    static std::vector<juce::String> wrap (const juce::String& text, int chars);
    // The rows as the page lays them out (cached).
    static const std::vector<Row>& rows();
    // The height of the box: padding, the h3 and its 8 px, the rows, 10 px, the hint (14 px), padding.
    static int boxHeight();

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HelpOverlay)
};

} // namespace tt::plugin::ui
