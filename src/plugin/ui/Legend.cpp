#include "plugin/ui/Legend.h"

#include <cstring>

#include "core/tables.h"
#include "plugin/ui/Theme.h"

namespace tt::plugin::ui
{

namespace
{
constexpr CurveId kCurves[3] = { CurveId::density, CurveId::offbeat, CurveId::repeat };

// CUR_BLURB (index.html:262)
const char* blurb (CurveId c) noexcept
{
    switch (c)
    {
        case CurveId::density: return "how many hits";
        case CurveId::offbeat: return "how far off the grid";
        case CurveId::repeat:  return "how much each bar echoes the last";
    }
    return "";
}

constexpr float kBtnGap = 8.0f;     // #legend button gap
constexpr float kLegendGap = 13.0f; // #legend gap
constexpr float kSnapGap = 9.0f;    // #legend .snap gap
constexpr float kSnapMargin = 2.0f; // margin-left
constexpr float kHitSlackY = 4.0f;  // the page's button is 11 px high; the hit area is a little taller
const juce::Colour kSepColour { 0xff333333 };                 // the dot between the curves (index.html:661)
const juce::Colour kBorderColour { 0xff262626 };              // border-left of .snap (:56)

float chars (const char* s) noexcept
{
    return monoWidth (static_cast<int> (std::strlen (s)), Legend::kFontPx);
}

juce::Rectangle<float> textArea (float x, float w) noexcept
{
    return { x, Legend::kTop, w + 2.0f, Legend::kFontPx };
}
}

const Legend::Layout& Legend::layout() noexcept
{
    static const Layout L = [] {
        Layout l;
        float x = kX;
        for (int i = 0; i < 3; ++i)
        {
            const char* name = curveName (kCurves[i]);
            const float nameW = chars (name);
            const float w = nameW + kBtnGap + chars (blurb (kCurves[i]));
            l.curve[static_cast<std::size_t> (i)] = { x, kTop, w, kFontPx };
            l.blurbX[static_cast<std::size_t> (i)] = x + nameW + kBtnGap;
            x += w;
            if (i < 2)
            {
                x += kLegendGap;
                l.sepX[i] = x;
                x += chars ("\xc2\xb7") * 0.5f;   // the dot is one char (UTF-8 is two bytes)
                x += kLegendGap;
            }
        }
        x += kLegendGap + kSnapMargin;
        l.borderX = x;
        x += 1.0f + kLegendGap;
        l.snapWordX = x;
        x += chars ("snap") + kSnapGap;
        for (int i = 0; i < 4; ++i)
        {
            const float w = chars (tt::kSnaps[static_cast<std::size_t> (i)].data());
            l.snap[static_cast<std::size_t> (i)] = { x, kTop, w, kFontPx };
            x += w + kSnapGap;
        }
        l.right = x - kSnapGap;
        return l;
    }();
    return L;
}

Legend::Legend (UiContext& c) : UiPart (c)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    subs += ctx.onUiChange.connect ([this] (UiChange ch) {
        if (ch == UiChange::curve || ch == UiChange::snap)
            repaint();
    });
}

bool Legend::handleKey (const juce::KeyPress&)
{
    return false;
}

void Legend::resized()
{
    // The editor hands us 800 px; the line ends further right (see the header).
    if (getWidth() > 0 && getWidth() < kWidth)
        setSize (kWidth, getHeight());
}

juce::Rectangle<int> Legend::zone() const noexcept
{
    const auto& l = layout();
    return juce::Rectangle<float> (kX, kTop, l.right - kX, kFontPx).getSmallestIntegerContainer();
}

juce::Rectangle<float> Legend::curveRect (CurveId c) const noexcept
{
    return layout().curve[static_cast<std::size_t> (c)];
}

juce::Rectangle<float> Legend::snapRect (int i) const noexcept
{
    return layout().snap[static_cast<std::size_t> (juce::jlimit (0, 3, i))];
}

juce::Rectangle<float> Legend::snapGroupRect() const noexcept
{
    const auto& l = layout();
    return { l.borderX, kTop, l.right - l.borderX, kFontPx };
}

int Legend::itemAt (juce::Point<float> p) const noexcept
{
    const auto& l = layout();
    for (int i = 0; i < 3; ++i)
        if (l.curve[static_cast<std::size_t> (i)].expanded (0.0f, kHitSlackY).contains (p))
            return i;
    for (int i = 0; i < 4; ++i)
        if (l.snap[static_cast<std::size_t> (i)].expanded (0.0f, kHitSlackY).contains (p))
            return 3 + i;
    return -1;
}

bool Legend::hitTest (int x, int y)
{
    return itemAt ({ static_cast<float> (x) + 0.5f, static_cast<float> (y) + 0.5f }) >= 0;
}

void Legend::mouseMove (const juce::MouseEvent& e)
{
    const int i = itemAt (e.position);
    if (i != hover_)
    {
        hover_ = i;
        repaint();
    }
}

void Legend::mouseExit (const juce::MouseEvent&)
{
    if (hover_ != -1)
    {
        hover_ = -1;
        repaint();
    }
}

void Legend::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mouseWasClicked() || e.mods.isPopupMenu())
        return;
    const int i = itemAt (e.position);
    if (i < 0)
        return;
    if (i < 3)
    {
        ctx.setCurve (kCurves[i]);                                // selectCurve (:656)
        return;
    }
    const std::string snap (tt::kSnaps[static_cast<std::size_t> (i - 3)]);
    ctx.setSnap (snap);
    ctx.say (snap == "off" ? juce::String ("snap off: dots go anywhere")
                           : juce::String ("snap: dots land on ") + juce::String (snap == "16th" ? std::string ("16ths") : snap + "s"));   // :663
}

void Legend::paint (juce::Graphics& g)
{
    const auto& l = layout();
    const CurveId sel = ctx.ui().curve;
    const std::string& snap = ctx.ui().snap;

    auto draw = [&] (const juce::String& text, float x, juce::Colour c, bool glow) {
        const auto area = textArea (x, monoWidth (text.length(), kFontPx));
        if (glow)
            glow_.draw (g, text, kFontPx, 400, c, area, juce::Justification::centredLeft, 8.0f);
        g.setFont (mono (kFontPx));
        g.setColour (c);
        g.drawText (text, area, juce::Justification::centredLeft, false);
    };

    for (int i = 0; i < 3; ++i)
    {
        const CurveId k = kCurves[i];
        const bool on = k == sel;
        const auto& r = l.curve[static_cast<std::size_t> (i)];
        const juce::Colour name = on ? curveColour (k) : hover_ == i ? grey::t1 : grey::t2;
        draw (curveName (k), r.getX(), name, on);
        draw (blurb (k), l.blurbX[static_cast<std::size_t> (i)], on ? grey::t2 : grey::t3, false);
        if (i < 2)
            draw (juce::String::fromUTF8 ("\xc2\xb7"), l.sepX[i], kSepColour, false);
    }

    g.setColour (kBorderColour);
    g.fillRect (l.borderX, kTop, 1.0f, kFontPx);
    draw ("snap", l.snapWordX, grey::t3, false);
    for (int i = 0; i < 4; ++i)
    {
        const std::string mode (tt::kSnaps[static_cast<std::size_t> (i)]);
        const bool on = mode == snap;
        const juce::Colour c = on ? grey::t1 : hover_ == 3 + i ? grey::t1 : grey::t2;
        draw (juce::String (mode), l.snap[static_cast<std::size_t> (i)].getX(), c, on);
    }
}

} // namespace tt::plugin::ui
