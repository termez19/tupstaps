#include "plugin/ui/Controls.h"

#include <algorithm>
#include <cmath>

namespace tt::plugin::ui
{

namespace
{
    // The page rounds with Math.round (half up).
    double roundHalfUp (double x) noexcept { return std::floor (x + 0.5); }

    juce::String hexOf (juce::uint32 v) { return juce::String::toHexString (static_cast<int> (v)); }
}

// ---- TextGlow and the bar glow ---------------------------------------------------------------------------------------

void TextGlow::draw (juce::Graphics& g, const juce::String& text, float px, int weight, juce::Colour c,
                     juce::Rectangle<float> area, juce::Justification j, float blur)
{
    if (text.isEmpty() || area.isEmpty() || ! (blur > 0.0f))
        return;

    const float scale = std::max (0.01f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int pad = static_cast<int> (std::ceil (blur * 1.5f));
    const juce::String tag = juce::String (px, 2) + "|" + juce::String (weight) + "|" + hexOf (c.getARGB()) + "|"
                             + juce::String (area.getWidth(), 2) + "x" + juce::String (area.getHeight(), 2) + "|"
                             + juce::String (j.getFlags()) + "|" + juce::String (static_cast<int> (std::lround (scale * 1000.0f))) + "|"
                             + juce::String (blur, 2);

    Entry* hit = nullptr;
    for (auto& e : entries)
        if (e.tag == tag && e.text == text)
        {
            hit = &e;
            break;
        }

    if (hit == nullptr)
    {
        const int w = static_cast<int> (std::ceil ((area.getWidth() + 2.0f * pad) * scale));
        const int h = static_cast<int> (std::ceil ((area.getHeight() + 2.0f * pad) * scale));
        if (w <= 0 || h <= 0)
            return;

        juce::Image mask (juce::Image::SingleChannel, w, h, true);
        {
            juce::Graphics gm (mask);
            gm.addTransform (juce::AffineTransform::scale (scale));
            gm.setColour (juce::Colours::white);
            gm.setFont (mono (px, weight));
            gm.drawText (text, juce::Rectangle<float> (static_cast<float> (pad), static_cast<float> (pad), area.getWidth(), area.getHeight()), j, false);
        }
        {
            juce::Image::BitmapData bits (mask, juce::Image::BitmapData::readWrite);
            glowBlur (bits.data, w, h, bits.lineStride, 0.5f * blur * scale);
        }

        juce::Image out (juce::Image::ARGB, w, h, true);
        {
            juce::Image::BitmapData src (mask, juce::Image::BitmapData::readOnly);
            juce::Image::BitmapData dst (out, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < h; ++y)
            {
                const auto* row = src.getLinePointer (y);
                for (int x = 0; x < w; ++x)
                {
                    const int a = row[x] * c.getAlpha() / 255;
                    dst.setPixelColour (x, y, juce::Colour (c.getRed(), c.getGreen(), c.getBlue(), static_cast<juce::uint8> (a)));
                }
            }
        }

        if (entries.size() >= kMaxEntries)
            entries.erase (entries.begin());
        Entry e;
        e.text = text;
        e.tag = tag;
        e.image = out;
        e.pad = pad;
        e.token = CacheBytesToken (static_cast<std::size_t> (w) * static_cast<std::size_t> (h) * 4);
        entries.push_back (std::move (e));
        hit = &entries.back();
        ++bakeCount;
    }

    const juce::Graphics::ScopedSaveState state (g);
    g.drawImageTransformed (hit->image,
                            juce::AffineTransform::scale (1.0f / scale).translated (area.getX() - static_cast<float> (hit->pad),
                                                                                    area.getY() - static_cast<float> (hit->pad)),
                            false);
}

// box-shadow: 0 0 5px c of a 3 px bar: sigma 2.5 gives about .35 / .23 / .13 / .07 / .03 at 2..6 px from the bar's
// middle line. Stacked rounded rects of growing size, each with the step of that profile.
void paintBarGlow (juce::Graphics& g, juce::Rectangle<float> bar, juce::Colour c)
{
    static constexpr float alphas[] { 0.10f, 0.10f, 0.09f, 0.06f, 0.04f };
    for (int i = 4; i >= 0; --i)
    {
        const float grow = static_cast<float> (i + 1);
        g.setColour (c.withAlpha (alphas[i]));
        g.fillRoundedRectangle (bar.expanded (grow), grow);
    }
}

// ---- SliderRow -------------------------------------------------------------------------------------------------------

SliderRow::SliderRow (Spec spec) : spec_ (std::move (spec)), value_ (spec_.def)
{
    setSize (384, kHeight);
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
}

void SliderRow::setValue (double v)
{
    if (v == value_)
        return;
    value_ = v;
    repaint();
}

double SliderRow::fraction() const noexcept
{
    const double range = spec_.max - spec_.min;
    if (! (range > 0.0))
        return 0.0;
    return std::clamp ((value_ - spec_.min) / range, 0.0, 1.0);
}

void SliderRow::setDisplayOnly (bool on)
{
    displayOnly_ = on;
    pressed_ = false;
    setInterceptsMouseClicks (! on, false);
    setMouseCursor (on ? juce::MouseCursor::NormalCursor : juce::MouseCursor::LeftRightResizeCursor);
    repaint();
}

void SliderRow::setDisplayText (const juce::String& text)
{
    if (text == displayText_)
        return;
    displayText_ = text;
    repaint();
}

juce::String SliderRow::valueText() const
{
    if (displayText_.isNotEmpty())
        return displayText_;
    return spec_.format ? spec_.format (value_) : juce::String (value_, 2);
}

juce::Rectangle<float> SliderRow::trackRect (float width) noexcept
{
    const float x0 = monoWidth (static_cast<int> (kLabelCh), kFontPx);
    const float x1 = width - monoWidth (static_cast<int> (kValueCh), kFontPx);
    return { x0, 0.0f, std::max (0.0f, x1 - x0), static_cast<float> (kHeight) };
}

double SliderRow::dragValue (const Spec& s, double v0, double dx, double trackW, bool shift) noexcept
{
    if (! (trackW > 0.0))
        return v0;
    double v = std::clamp (v0 + dx / trackW * (s.max - s.min) * (shift ? static_cast<double> (kShiftFactor) : 1.0), s.min, s.max);
    if (s.step > 0.0)
        v = roundHalfUp (v / s.step) * s.step;
    return v;
}

void SliderRow::paint (juce::Graphics& g)
{
    const auto w = static_cast<float> (getWidth());
    const auto track = trackRect (w);
    const float labelW = track.getX();

    g.setFont (mono (kFontPx));
    g.setColour (hover_ && ! displayOnly_ ? grey::t1 : grey::t2);
    g.drawText (spec_.label, juce::Rectangle<float> (0.0f, 0.0f, std::max (labelW, monoWidth (spec_.label.length(), kFontPx) + 2.0f), static_cast<float> (kHeight)), juce::Justification::centredLeft, false);

    // .tk::before: a 1 px line at 11 px, #262626.
    g.setColour (grey::line);
    g.fillRect (track.getX(), 11.0f, track.getWidth(), 1.0f);

    // .tk i: 3 px high at 10 px, the colour with a glow.
    const float fw = static_cast<float> (fraction()) * track.getWidth();
    if (fw > 0.0f)
    {
        const juce::Rectangle<float> bar (track.getX(), 10.0f, fw, 3.0f);
        paintBarGlow (g, bar, spec_.colour);
        g.setColour (spec_.colour);
        g.fillRect (bar);
    }

    g.setFont (mono (kFontPx));
    g.setColour (grey::t1);
    g.drawText (valueText(), juce::Rectangle<float> (w - monoWidth (static_cast<int> (kValueCh), kFontPx), 0.0f,
                                                      monoWidth (static_cast<int> (kValueCh), kFontPx), static_cast<float> (kHeight)),
                juce::Justification::centredRight, false);
}

void SliderRow::mouseEnter (const juce::MouseEvent&)
{
    hover_ = true;
    repaint();
}

void SliderRow::mouseExit (const juce::MouseEvent&)
{
    hover_ = false;
    repaint();
}

void SliderRow::mouseDown (const juce::MouseEvent& e)
{
    if (displayOnly_ || ! e.mods.isLeftButtonDown())
        return;
    pressed_ = true;
    moved_ = false;
    pressValue_ = value_;
    pressX_ = e.position.x;
}

void SliderRow::mouseDrag (const juce::MouseEvent& e)
{
    if (! pressed_)
        return;
    const float dx = e.position.x - pressX_;
    if (! moved_)
    {
        if (std::abs (dx) < kDragThreshold)
            return;
        moved_ = true;
        if (onBegin)
            onBegin();
    }
    value_ = dragValue (spec_, pressValue_, dx, trackRect (static_cast<float> (getWidth())).getWidth(), e.mods.isShiftDown());
    repaint();
    if (onChange)
        onChange (value_);
}

void SliderRow::mouseUp (const juce::MouseEvent&)
{
    const bool was = pressed_ && moved_;
    pressed_ = false;
    moved_ = false;
    if (was && onEnd)
        onEnd();
}

void SliderRow::mouseDoubleClick (const juce::MouseEvent&)
{
    if (displayOnly_)
        return;
    pressed_ = false;
    moved_ = false;
    if (onBegin)
        onBegin();
    value_ = spec_.def;
    repaint();
    if (onChange)
        onChange (value_);
    if (onEnd)
        onEnd();
}

// ---- ChipRow -------------------------------------------------------------------------------------------------------------

ChipRow::ChipRow (juce::String label, std::vector<Chip> chips, juce::Colour colour, bool wrap)
    : label_ (std::move (label)), colour_ (colour), wrap_ (wrap)
{
    chips_.reserve (chips.size());
    for (auto& c : chips)
        chips_.push_back ({ std::move (c), false, false });
    setSize (384, kHeight);
    setMouseCursor (juce::MouseCursor::NormalCursor);
}

int ChipRow::indexOf (const juce::String& id) const
{
    for (std::size_t i = 0; i < chips_.size(); ++i)
        if (chips_[i].chip.id == id)
            return static_cast<int> (i);
    return -1;
}

void ChipRow::setOn (const juce::String& id, bool on)
{
    if (const int i = indexOf (id); i >= 0 && chips_[static_cast<std::size_t> (i)].on != on)
    {
        chips_[static_cast<std::size_t> (i)].on = on;
        repaint();
    }
}

void ChipRow::setOnly (const juce::String& id)
{
    for (auto& s : chips_)
        s.on = s.chip.id == id;
    repaint();
}

bool ChipRow::isOn (const juce::String& id) const
{
    const int i = indexOf (id);
    return i >= 0 && chips_[static_cast<std::size_t> (i)].on;
}

void ChipRow::setDisabled (const juce::String& id, bool disabled)
{
    if (const int i = indexOf (id); i >= 0 && chips_[static_cast<std::size_t> (i)].disabled != disabled)
    {
        chips_[static_cast<std::size_t> (i)].disabled = disabled;
        repaint();
    }
}

bool ChipRow::isDisabled (const juce::String& id) const
{
    const int i = indexOf (id);
    return i >= 0 && chips_[static_cast<std::size_t> (i)].disabled;
}

std::vector<juce::Rectangle<float>> ChipRow::layout (float width) const
{
    std::vector<juce::Rectangle<float>> out;
    out.reserve (chips_.size());

    float x = 0.0f;
    int row = 0, inRow = 0;
    if (label_.isNotEmpty())
    {
        x = monoWidth (static_cast<int> (kLabelCh), kFontPx) + kGap;   // .lb is a flex item of 8ch; the gap follows it
        inRow = 1;
    }
    for (const auto& s : chips_)
    {
        const float w = monoWidth (s.chip.text.length(), kFontPx);
        if (wrap_ && inRow > 0 && x + w > width)
        {
            ++row;
            x = 0.0f;
            inRow = 0;
        }
        const float y = wrap_ ? static_cast<float> (row) * (kLineH + kRowGap) : (static_cast<float> (kHeight) - kLineH) / 2.0f;
        out.emplace_back (x, y, w, kLineH);
        x += w + kGap;
        ++inRow;
    }
    return out;
}

int ChipRow::heightForWidth (float width) const
{
    if (! wrap_)
        return kHeight;
    const auto rects = layout (width);
    float bottom = kLineH;
    for (const auto& r : rects)
        bottom = std::max (bottom, r.getBottom());
    return static_cast<int> (std::ceil (bottom)) + kWrapMarginBottom;
}

int ChipRow::chipAt (juce::Point<float> p) const
{
    const auto rects = layout (static_cast<float> (getWidth()));
    for (std::size_t i = 0; i < rects.size(); ++i)
        if (rects[i].contains (p))
            return static_cast<int> (i);
    return -1;
}

void ChipRow::paint (juce::Graphics& g)
{
    const auto rects = layout (static_cast<float> (getWidth()));
    const float labelY = wrap_ ? 0.0f : (static_cast<float> (kHeight) - kLineH) / 2.0f;

    g.setFont (mono (kFontPx));
    if (label_.isNotEmpty())
    {
        g.setColour (grey::t2);
        g.drawText (label_, juce::Rectangle<float> (0.0f, labelY, std::max (monoWidth (static_cast<int> (kLabelCh), kFontPx), monoWidth (label_.length(), kFontPx) + 2.0f), kLineH), juce::Justification::centredLeft, false);
    }

    for (std::size_t i = 0; i < chips_.size(); ++i)
    {
        const auto& s = chips_[i];
        const auto& r = rects[i];
        juce::Colour c = s.disabled ? grey::dim : s.on ? colour_ : static_cast<int> (i) == hover_ ? grey::t1 : grey::t3;
        if (s.on && ! s.disabled)
            glow_.draw (g, s.chip.text, kFontPx, 400, colour_, r, juce::Justification::centredLeft, 8.0f);
        g.setFont (mono (kFontPx));
        g.setColour (c);
        g.drawText (s.chip.text, r.withWidth (r.getWidth() + 2.0f), juce::Justification::centredLeft, false);
    }
}

void ChipRow::mouseMove (const juce::MouseEvent& e)
{
    int i = chipAt (e.position);
    if (i >= 0 && chips_[static_cast<std::size_t> (i)].disabled)
        i = -1;
    setMouseCursor (i >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    if (i != hover_)
    {
        hover_ = i;
        repaint();
    }
}

void ChipRow::mouseExit (const juce::MouseEvent&)
{
    if (hover_ != -1)
    {
        hover_ = -1;
        repaint();
    }
}

void ChipRow::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mouseWasClicked() || e.mods.isPopupMenu())
        return;
    const int i = chipAt (e.position);
    if (i < 0 || chips_[static_cast<std::size_t> (i)].disabled)
        return;
    if (onClick)
        onClick (chips_[static_cast<std::size_t> (i)].chip.id);
}

// ---- TextBtn -----------------------------------------------------------------------------------------------------------------

namespace
{
    // drop-shadow(0 0 3px c) drop-shadow(0 0 8px c) on a 1.2 px stroke: a wide soft halo and a tight glow; the layer
    // with blur 3 carries the stroke itself.
    inline constexpr GlowRecipe kBtnRecipe { { { { 8.0f, 1.2f, 0.6f, 0.0f }, { 3.0f, 1.2f, 1.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } } }, 2 };
}

TextBtn::TextBtn (juce::String text, juce::Colour colour) : text_ (std::move (text)), colour_ (colour)
{
    setSize (preferredWidth(), kHeight);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

TextBtn::~TextBtn()
{
    stopTimer();
}

void TextBtn::setText (const juce::String& t)
{
    if (t == text_)
        return;
    text_ = t;
    repaint();
}

void TextBtn::setIcon (const juce::Path& p)
{
    icon_ = p;
    glow_.clear();
    repaint();
}

void TextBtn::setColour (juce::Colour c)
{
    colour_ = c;
    repaint();
}

void TextBtn::setCompact (bool on)
{
    compact_ = on;
    repaint();
}

void TextBtn::setDisabled (bool on)
{
    disabled_ = on;
    setMouseCursor (on ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
    repaint();
}

void TextBtn::setOn (bool on)
{
    on_ = on;
    repaint();
}

void TextBtn::setHot (bool on)
{
    if (hot_ == on)
        return;
    hot_ = on;
    if (! on)
        stopTimer();
    repaint();
}

void TextBtn::flash()
{
    hot_ = true;
    startTimer (kHotMs);
    repaint();
}

void TextBtn::timerCallback()
{
    stopTimer();
    hot_ = false;
    repaint();
}

int TextBtn::preferredWidth() const
{
    const bool hasIcon = ! icon_.isEmpty();
    float content = hasIcon ? kIconW : 0.0f;
    if (text_.isNotEmpty())
        content += (hasIcon ? kIconGap : 0.0f) + monoWidth (text_.length(), kFontPx);
    const int pad = compact_ ? kPadCompact : kPad;
    const int w = static_cast<int> (std::ceil (content - 0.001f)) + 2 * pad;
    return compact_ ? w : std::max (kMinW, w);
}

void TextBtn::paint (juce::Graphics& g)
{
    const bool lit = hot_ || on_;
    const juce::Colour c = lit ? colour_ : disabled_ ? grey::dim : hover_ ? grey::t1 : grey::t2;

    const bool hasIcon = ! icon_.isEmpty();
    const float textW = text_.isNotEmpty() ? monoWidth (text_.length(), kFontPx) : 0.0f;
    const float content = (hasIcon ? kIconW : 0.0f) + (hasIcon && textW > 0.0f ? kIconGap : 0.0f) + textW;
    float x = std::floor ((static_cast<float> (getWidth()) - content) / 2.0f);
    const float h = static_cast<float> (getHeight());

    if (hasIcon)
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.addTransform (juce::AffineTransform::translation (x, std::floor ((h - kIconH) / 2.0f)));
        if (lit)
            glow_.draw (g, icon_, colour_, kBtnRecipe, 1, 1.0f);
        else
        {
            g.setColour (c);
            g.strokePath (icon_, juce::PathStrokeType (kStroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        x += kIconW + kIconGap;
    }
    if (text_.isNotEmpty())
    {
        g.setFont (mono (kFontPx));
        g.setColour (c);
        g.drawText (text_, juce::Rectangle<float> (x, 0.0f, textW + 2.0f, h), juce::Justification::centredLeft, false);
    }
}

void TextBtn::mouseEnter (const juce::MouseEvent&)
{
    hover_ = true;
    repaint();
}

void TextBtn::mouseExit (const juce::MouseEvent&)
{
    hover_ = false;
    repaint();
}

void TextBtn::mouseUp (const juce::MouseEvent& e)
{
    if (disabled_ || ! e.mouseWasClicked() || e.mods.isPopupMenu() || ! getLocalBounds().contains (e.getPosition()))
        return;
    if (onClick)
        onClick();
}

// ---- ValueTip ----------------------------------------------------------------------------------------------------------------

ValueTip::ValueTip()
{
    setInterceptsMouseClicks (false, false);
    setVisible (false);
}

juce::Rectangle<float> ValueTip::boxFor (juce::Rectangle<float> anchor, int chars) noexcept
{
    const float w = monoWidth (chars, kFontPx) + 2.0f * kPadX, h = kFontPx + 2.0f * kPadY;
    return { anchor.getCentreX() - w / 2.0f, anchor.getBottom() + kGapBelow, w, h };   // translateX(-50%), 2 px under
}

void ValueTip::showAt (juce::Rectangle<int> anchor, const juce::String& text)
{
    text_ = text;
    // The outline is 1 px outside the box: the component is the box grown by 1.
    const auto box = boxFor (anchor.toFloat(), text.length());
    setBounds (box.expanded (1.0f).getSmallestIntegerContainer());
    setVisible (true);
    toFront (false);
    repaint();
}

void ValueTip::hide()
{
    setVisible (false);
}

void ValueTip::paint (juce::Graphics& g)
{
    g.fillAll (grey::line);
    const auto inner = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (grey::bg);
    g.fillRect (inner);
    g.setColour (grey::t1);
    g.setFont (mono (kFontPx));
    g.drawText (text_, inner, juce::Justification::centred, false);
}

} // namespace tt::plugin::ui
