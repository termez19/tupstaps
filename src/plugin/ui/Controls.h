// The small shared controls of the page, from the CSS of proto/index.html (logical px of the 1280 x 800 frame): the
// slider row (.frow, :113-122, 1116-1137), the chip row (.chips, :123-131, 1138-1147), the button of the top line
// (.fb, :29-38) and the value tip of a drag (#dval, :85). The panels and the stage are built from them. Message thread only.
//
// Text in JetBrains Mono is 0.6 em wide per char, so CSS "14ch" at 11 px is 92.4 px: text widths here are
// chars * 0.6 * size (no font measuring), the same numbers the page lays out with.
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/ui/Glow.h"
#include "plugin/ui/Theme.h"

namespace tt::plugin::ui
{

inline constexpr float kMonoAdvance = 0.6f;                                       // em per char of JetBrains Mono
inline float monoWidth (int chars, float px) noexcept { return static_cast<float> (chars) * kMonoAdvance * px; }

// ---- text with a glow (CSS text-shadow: 0 0 Bpx colour) ----------------------------------------------------------

// A baked blur of a text, cached per (text, size, weight, colour, box, scale). Draw it, then draw the text itself on top.
class TextGlow
{
public:
    static constexpr std::size_t kMaxEntries = 32;

    TextGlow() = default;
    TextGlow (const TextGlow&) = delete;
    TextGlow& operator= (const TextGlow&) = delete;

    // The shadow of `text` as drawn by g.drawText (text, area, justification). blur = the page's shadow blur (sigma = blur / 2).
    void draw (juce::Graphics& g, const juce::String& text, float px, int weight, juce::Colour c, juce::Rectangle<float> area,
               juce::Justification j, float blur = 8.0f);
    void clear() { entries.clear(); }
    std::size_t size() const noexcept { return entries.size(); }
    int bakes() const noexcept { return bakeCount; }

private:
    struct Entry
    {
        juce::String text, tag;   // tag = the rest of the key as a string
        juce::Image image;
        int pad = 0;
        CacheBytesToken token;
    };

    std::vector<Entry> entries;
    int bakeCount = 0;
};

// The glow of an element drawn as a stack of rounded rects (CSS box-shadow: 0 0 Bpx colour of a thin bar): cheap, no cache.
void paintBarGlow (juce::Graphics& g, juce::Rectangle<float> bar, juce::Colour c);

// ---- the slider row ----------------------------------------------------------------------------------------------

// .frow: a label 14ch wide, the track, the value 7ch wide, 22 px high, 11 px type. The whole row is the handle: drag
// along it to change the value over the track width (Shift = 5 times finer, the page's 0.2), double click = the default.
// The callbacks give an undo step: onBegin once before the first change of a gesture (the drag passed 2 px, or a double
// click), onChange for every new value, onEnd when the gesture is over.
//
// Display only (setDisplayOnly): the row takes no mouse; the text of the value comes from outside (setDisplayText)
// and may say more than the range (a peak above the scale); the fill stands at the edge when the value is out of range.
class SliderRow final : public juce::Component
{
public:
    static constexpr int kHeight = 22;
    static constexpr float kFontPx = 11.0f;
    static constexpr float kLabelCh = 14.0f, kValueCh = 7.0f;
    static constexpr float kDragThreshold = 2.0f;   // px before a press becomes a drag
    static constexpr float kShiftFactor = 0.2f;

    struct Spec
    {
        juce::String label;
        double min = 0.0, max = 1.0, def = 0.0;
        double step = 0.0;                               // 0 = continuous; else the value is rounded to a multiple
        juce::Colour colour = accent::main;              // the page's --c of the row
        std::function<juce::String (double)> format;     // the text of the value; null = 2 decimals
    };

    explicit SliderRow (Spec spec);

    const Spec& spec() const noexcept { return spec_; }

    // The value, set from outside (no callbacks). It is kept as given; the fill is clamped to the track.
    void setValue (double v);
    double value() const noexcept { return value_; }
    double fraction() const noexcept;   // 0..1 of the fill

    // Display only: no mouse; the value text is given by setDisplayText when it is not empty.
    void setDisplayOnly (bool on);
    bool isDisplayOnly() const noexcept { return displayOnly_; }
    void setDisplayText (const juce::String& text);
    juce::String valueText() const;     // what the value column says now

    // The track in the row's own coordinates for a row `width` wide (between the label and the value).
    static juce::Rectangle<float> trackRect (float width) noexcept;
    // The value after a drag of dx px from a press at value v0 on a track trackW wide (:1128-1130): the range moves by
    // dx / trackW, Shift 5 times less, clamped, then rounded to the step.
    static double dragValue (const Spec& s, double v0, double dx, double trackW, bool shift) noexcept;

    std::function<void()> onBegin;
    std::function<void (double)> onChange;
    std::function<void()> onEnd;

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    Spec spec_;
    double value_ = 0.0;
    bool displayOnly_ = false, hover_ = false, pressed_ = false, moved_ = false;
    double pressValue_ = 0.0;
    float pressX_ = 0.0f;
    juce::String displayText_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SliderRow)
};

// ---- the chip row ------------------------------------------------------------------------------------------------

// .chips: a row of text buttons, 12 px apart, 11 px type, optional label 8ch wide in front. Any number of chips can be
// lit (the page's get(v) per chip); a disabled chip is dim and takes no click. With `wrap` the chips flow onto more rows
// (6 px between rows) and the height follows the width (heightForWidth); otherwise the row is 24 px high.
class ChipRow final : public juce::Component
{
public:
    static constexpr float kFontPx = 11.0f, kGap = 12.0f, kRowGap = 6.0f, kLabelCh = 8.0f, kLineH = 11.0f;
    static constexpr int kHeight = 24, kWrapMarginBottom = 4;

    struct Chip
    {
        juce::String id, text;
    };

    ChipRow (juce::String label, std::vector<Chip> chips, juce::Colour colour = accent::main, bool wrap = false);

    void setOn (const juce::String& id, bool on);
    void setOnly (const juce::String& id);              // lights this chip and no other
    bool isOn (const juce::String& id) const;
    void setDisabled (const juce::String& id, bool disabled);
    bool isDisabled (const juce::String& id) const;
    int count() const noexcept { return static_cast<int> (chips_.size()); }
    juce::Colour colour() const noexcept { return colour_; }   // the colour of a lit chip

    // Where each chip is in a row `width` wide (own coordinates); the label is not in the list. Same rects the mouse uses.
    std::vector<juce::Rectangle<float>> layout (float width) const;
    // The height the row wants at this width.
    int heightForWidth (float width) const;
    // The chip under a point (own coordinates), -1 for none (disabled chips count: ask isDisabled).
    int chipAt (juce::Point<float> p) const;

    std::function<void (const juce::String& id)> onClick;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    struct State
    {
        Chip chip;
        bool on = false, disabled = false;
    };
    int indexOf (const juce::String& id) const;

    juce::String label_;
    std::vector<State> chips_;
    juce::Colour colour_;
    bool wrap_;
    int hover_ = -1;
    TextGlow glow_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChipRow)
};

// ---- the button of the top line -----------------------------------------------------------------------------------

// .fb: 32 px high, at least 40 wide, 8 px padding, an optional icon (a Path in a 22 x 18 box, stroked 1.2 px, round) and
// a text 11 px, 7 px apart. Grey (t2), white on hover (t1), dim when disabled; `hot` (the page's flash of 180 ms after
// a keyboard action) and `on` (the play button) take the button's colour and the icon glows.
class TextBtn final : public juce::Component, private juce::Timer
{
public:
    static constexpr int kHeight = 32, kMinW = 40, kPad = 8, kPadCompact = 9;
    static constexpr float kIconW = 22.0f, kIconH = 18.0f, kIconGap = 7.0f, kFontPx = 11.0f, kStroke = 1.2f;
    static constexpr int kHotMs = 180;

    explicit TextBtn (juce::String text = {}, juce::Colour colour = accent::main);
    ~TextBtn() override;

    void setText (const juce::String&);
    void setIcon (const juce::Path& iconIn22x18);
    void setColour (juce::Colour);          // the page's --c of the button
    void setCompact (bool);                 // .dsub .fb: no minimum width, 9 px padding
    void setDisabled (bool);                // .dis
    void setOn (bool);                      // lit like hot, until switched off
    bool isDisabled() const noexcept { return disabled_; }
    bool isOn() const noexcept { return on_; }

    // Hot for 180 ms (flash(): starts the timer), or set by hand (the tool shoots a hot button).
    void flash();
    void setHot (bool);
    bool isHot() const noexcept { return hot_; }

    // The width the content asks for (also what a row of buttons lays out with).
    int preferredWidth() const;

    std::function<void()> onClick;

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void timerCallback() override;

    juce::String text_;
    juce::Path icon_;
    juce::Colour colour_;
    bool compact_ = false, disabled_ = false, on_ = false, hot_ = false, hover_ = false;
    GlowCache glow_ { 8 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TextBtn)
};

// ---- the value tip of a drag --------------------------------------------------------------------------------------

// #dval: black box, 1 px line outline, 4 / 7 px padding, 11 px type in t1, centred under an anchor, 2 px below it. The
// owner adds it to a component above everything; it takes no mouse.
class ValueTip final : public juce::Component
{
public:
    static constexpr float kFontPx = 11.0f, kPadX = 7.0f, kPadY = 4.0f, kGapBelow = 2.0f;

    ValueTip();

    // Shows `text` under `anchor` (the coordinates of this component's parent).
    void showAt (juce::Rectangle<int> anchor, const juce::String& text);
    void hide();
    const juce::String& text() const noexcept { return text_; }

    // The bounds of the box (without the outline) for an anchor and a text of `chars` chars; the page does not clamp them.
    static juce::Rectangle<float> boxFor (juce::Rectangle<float> anchor, int chars) noexcept;

    void paint (juce::Graphics&) override;

private:
    juce::String text_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ValueTip)
};

} // namespace tt::plugin::ui
