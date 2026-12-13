#include "plugin/ui/StylePicker.h"

#include <cmath>

namespace tt::plugin::ui
{

// ---- the row ----------------------------------------------------------------------------------------------------------

StylePicker::StylePicker (juce::String label, juce::Colour colour) : label_ (std::move (label)), colour_ (colour)
{
    setSize (384, ChipRow::kHeight);
}

void StylePicker::setCurrent (const juce::String& name)
{
    if (name != current_)
    {
        current_ = name;
        repaint();
    }
}

void StylePicker::setCount (int n)
{
    if (n != count_)
    {
        count_ = n;
        repaint();
    }
}

juce::String StylePicker::countText (int n)
{
    return juce::String (n) + (n == 1 ? " style" : " styles");
}

juce::Rectangle<float> StylePicker::nameRect() const
{
    // The label is a flex item of 8ch and a gap of 12 follows it, as in a ChipRow.
    const float x = monoWidth (static_cast<int> (ChipRow::kLabelCh), ChipRow::kFontPx) + ChipRow::kGap;
    return { x, (static_cast<float> (ChipRow::kHeight) - ChipRow::kLineH) / 2.0f, monoWidth (current_.length(), ChipRow::kFontPx), ChipRow::kLineH };
}

juce::Rectangle<float> StylePicker::hitRect() const
{
    const auto r = nameRect();
    // the name, a 6 px margin and the triangle (one char wide)
    return r.withWidth (r.getWidth() + 6.0f + monoWidth (1, ChipRow::kFontPx));
}

void StylePicker::paint (juce::Graphics& g)
{
    const float labelY = (static_cast<float> (ChipRow::kHeight) - ChipRow::kLineH) / 2.0f;
    g.setFont (mono (ChipRow::kFontPx));
    g.setColour (grey::t2);
    g.drawText (label_, juce::Rectangle<float> (0.0f, labelY, std::max (monoWidth (static_cast<int> (ChipRow::kLabelCh), ChipRow::kFontPx),
                                                                          monoWidth (label_.length(), ChipRow::kFontPx) + 2.0f),
                                                ChipRow::kLineH),
                juce::Justification::centredLeft, false);

    const auto r = nameRect();
    glow_.draw (g, current_, ChipRow::kFontPx, 400, colour_, r, juce::Justification::centredLeft, 8.0f);
    g.setFont (mono (ChipRow::kFontPx));
    g.setColour (colour_);
    g.drawText (current_, r.withWidth (r.getWidth() + 2.0f), juce::Justification::centredLeft, false);

    // the small triangle after the name, in t3 (a path: the font may have no such glyph)
    const float tx = r.getRight() + 6.0f + monoWidth (1, ChipRow::kFontPx) * 0.5f;
    const float ty = static_cast<float> (ChipRow::kHeight) * 0.5f;
    juce::Path tri;
    tri.addTriangle (tx - 3.0f, ty - 1.5f, tx + 3.0f, ty - 1.5f, tx, ty + 2.0f);
    g.setColour (grey::t3);
    g.fillPath (tri);

    const juce::String n = countText (count_);
    g.setColour (grey::t3);
    g.drawText (n, juce::Rectangle<float> (static_cast<float> (getWidth()) - monoWidth (n.length(), ChipRow::kFontPx) - 2.0f, labelY,
                                           monoWidth (n.length(), ChipRow::kFontPx) + 2.0f, ChipRow::kLineH),
                juce::Justification::centredRight, false);
}

void StylePicker::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (hitRect().contains (e.position) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void StylePicker::mouseExit (const juce::MouseEvent&)
{
    setMouseCursor (juce::MouseCursor::NormalCursor);
}

void StylePicker::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mouseWasClicked() || e.mods.isPopupMenu())
        return;
    if (hitRect().contains (e.position) && onClick)
        onClick();
}

// ---- the list ---------------------------------------------------------------------------------------------------------

StyleList::StyleList()
{
    fitSize();
}

int StyleList::heightFor (int n) noexcept
{
    // outline, top padding, the lines, the margin and the hairline of the hint, its padding and line, bottom padding, outline
    return 1 + kPadTop + n * kRowH + kHintGap + 1 + kHintPadTop + kHintH + kPadBottom + 1;
}

void StyleList::fitSize()
{
    setSize (kMinW + 2, heightFor (count()));
}

int StyleList::indexOf (const juce::String& id) const
{
    for (std::size_t i = 0; i < items_.size(); ++i)
        if (items_[i].id == id)
            return static_cast<int> (i);
    return -1;
}

void StyleList::setItems (std::vector<Item> items)
{
    items_ = std::move (items);
    hover_ = -1;
    fitSize();
    repaint();
}

void StyleList::setCurrent (const juce::String& id)
{
    if (id != current_)
    {
        current_ = id;
        repaint();
    }
}

void StyleList::setDisabled (const juce::String& id, bool disabled)
{
    const int i = indexOf (id);
    if (i >= 0 && items_[static_cast<std::size_t> (i)].disabled != disabled)
    {
        items_[static_cast<std::size_t> (i)].disabled = disabled;
        repaint();
    }
}

bool StyleList::isDisabled (const juce::String& id) const
{
    const int i = indexOf (id);
    return i >= 0 && items_[static_cast<std::size_t> (i)].disabled;
}

juce::String StyleList::bpmText (const juce::String& id) const
{
    const int i = indexOf (id);
    return i >= 0 ? items_[static_cast<std::size_t> (i)].bpm : juce::String();
}

juce::Rectangle<int> StyleList::itemRect (int i) const
{
    return { 1, 1 + kPadTop + i * kRowH, getWidth() - 2, kRowH };
}

int StyleList::itemAt (juce::Point<float> p) const
{
    for (int i = 0; i < count(); ++i)
        if (itemRect (i).toFloat().contains (p))
            return i;
    return -1;
}

bool StyleList::take (const juce::String& id)
{
    const int i = indexOf (id);
    if (i < 0 || items_[static_cast<std::size_t> (i)].disabled)
        return false;
    if (onTake)
        onTake (id);
    return true;
}

void StyleList::paint (juce::Graphics& g)
{
    g.fillAll (grey::bg);
    g.setColour (grey::line);   // outline: 1px solid var(--line)
    g.drawRect (getLocalBounds(), 1);

    for (int i = 0; i < count(); ++i)
    {
        const auto& it = items_[static_cast<std::size_t> (i)];
        const auto row = itemRect (i).toFloat().reduced (static_cast<float> (kPadX), 0.0f);
        const bool on = it.id == current_ && ! it.disabled;
        const juce::Colour c = it.disabled ? grey::dim : on ? accent::main : i == hover_ ? grey::t1 : grey::t3;

        const auto nameBox = row.withWidth (monoWidth (it.id.length(), ChipRow::kFontPx));
        if (on)
            glow_.draw (g, it.id, ChipRow::kFontPx, 400, accent::main, nameBox, juce::Justification::centredLeft, 8.0f);
        g.setFont (mono (ChipRow::kFontPx));
        g.setColour (c);
        g.drawText (it.id, nameBox.withWidth (nameBox.getWidth() + 2.0f), juce::Justification::centredLeft, false);

        g.setColour (it.disabled ? grey::dim : grey::t3);
        g.drawText (it.bpm, row, juce::Justification::centredRight, false);
    }

    // the hint under a hairline
    const int hy = 1 + kPadTop + count() * kRowH + kHintGap;
    g.setColour (grey::line);
    g.fillRect (1 + kPadX, hy, getWidth() - 2 - 2 * kPadX, 1);
    g.setFont (mono (kHintPx));
    g.setColour (grey::t3);
    g.drawText (juce::String::fromUTF8 ("click: take \xc2\xb7 esc: close"),
                juce::Rectangle<int> (1 + kPadX, hy + 1 + kHintPadTop, getWidth() - 2 - 2 * kPadX, kHintH), juce::Justification::centredLeft, false);
}

void StyleList::mouseMove (const juce::MouseEvent& e)
{
    int i = itemAt (e.position);
    if (i >= 0 && items_[static_cast<std::size_t> (i)].disabled)
        i = -1;
    setMouseCursor (i >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    if (i != hover_)
    {
        hover_ = i;
        repaint();
    }
}

void StyleList::mouseExit (const juce::MouseEvent&)
{
    if (hover_ != -1)
    {
        hover_ = -1;
        repaint();
    }
}

void StyleList::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mouseWasClicked() || e.mods.isPopupMenu())
        return;
    const int i = itemAt (e.position);
    if (i >= 0)
        take (items_[static_cast<std::size_t> (i)].id);
}

} // namespace tt::plugin::ui
