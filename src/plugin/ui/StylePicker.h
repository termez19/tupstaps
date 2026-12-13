// The style row of the groove panel and the list it opens (proto/index.html: styleRow, openStyles, .sdd and #spop).
//
// StylePicker is the row: the label "style" in the label column of a ChipRow, the chosen style in the groove green with the
// glow of a lit chip, a small down triangle in t3, and "N styles" in t3 at the right edge. A click on the name or the triangle
// calls onClick; the owner decides what it opens.
// StyleList is the list under the row: a black box with a 1 px outline, one line per style of the genre (the name at the
// left, the bpm range at the right), a hint line at the bottom. It is a child of the panel, not of the row, because the row
// is only one line high and a child draws inside its parent.
#pragma once

#include <vector>

#include "plugin/ui/Controls.h"

namespace tt::plugin::ui
{

class StylePicker final : public juce::Component
{
public:
    explicit StylePicker (juce::String label, juce::Colour colour = accent::main);

    void setCurrent (const juce::String& name);
    void setCount (int n);
    const juce::String& current() const noexcept { return current_; }
    int count() const noexcept { return count_; }
    juce::Colour colour() const noexcept { return colour_; }   // the colour of the chosen style

    // "1 style" or "N styles".
    static juce::String countText (int n);
    // The text of the chosen style and the triangle after it (own coordinates): what a click and the hand cursor mean.
    juce::Rectangle<float> hitRect() const;

    std::function<void()> onClick;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> nameRect() const;

    juce::String label_, current_;
    juce::Colour colour_;
    int count_ = 0;
    TextGlow glow_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StylePicker)
};

class StyleList final : public juce::Component
{
public:
    static constexpr int kRowH = 20, kPadTop = 4, kPadBottom = 6, kPadX = 10, kMinW = 240, kHintGap = 4, kHintPadTop = 3, kHintH = 12;
    static constexpr float kHintPx = 9.5f;

    struct Item
    {
        juce::String id, bpm;
        bool disabled = false;
    };

    StyleList();

    void setItems (std::vector<Item> items);
    void setCurrent (const juce::String& id);
    void setDisabled (const juce::String& id, bool disabled);
    int count() const noexcept { return static_cast<int> (items_.size()); }
    const juce::String& current() const noexcept { return current_; }
    bool isDisabled (const juce::String& id) const;
    juce::String bpmText (const juce::String& id) const;   // "130-150", one number when the range is a point

    // The size of the box for n lines, outline included.
    static int heightFor (int n) noexcept;
    // Where a line is (own coordinates) and the line under a point, -1 for none.
    juce::Rectangle<int> itemRect (int i) const;
    int itemAt (juce::Point<float> p) const;

    // What a click on a line does: false when there is no such line or it is disabled.
    bool take (const juce::String& id);
    std::function<void (const juce::String& id)> onTake;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    int indexOf (const juce::String& id) const;
    void fitSize();

    std::vector<Item> items_;
    juce::String current_;
    int hover_ = -1;
    TextGlow glow_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StyleList)
};

} // namespace tt::plugin::ui
