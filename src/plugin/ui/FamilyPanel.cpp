#include "plugin/ui/FamilyPanel.h"

#include <algorithm>
#include <cmath>

#include "core/jsmath.h"
#include "plugin/ui/Controls.h"
#include "plugin/ui/LaneGlyphs.h"
#include "plugin/ui/MotionPrefs.h"

namespace tt::plugin::ui
{

namespace
{
// The baseline of a text of size px in a line box of height lineH whose top is at `top` (JetBrains Mono: ascent 1.02 em,
// descent 0.3 em, the line is centred on the content area).
float baselineIn (float top, float lineH, float px) noexcept
{
    return top + (lineH - 1.32f * px) * 0.5f + 1.02f * px;
}

// #famHead is a flex line aligned on the baseline of 'family' (12 px) and of the hint with the button (10 and 11 px): y 8 + 10.96.
constexpr float kHeadBaseline = 19.0f;
constexpr float kHintTop = 158.0f;                       // #famHint: bottom 12 of a panel 184 high, line 14
constexpr float kPadX = 18.0f;
constexpr float kHintX = 126.0f;                         // the right end at 402 minus 35 chars of 6 px and the button of 66
constexpr float kLitterX = 336.0f;

// '&nbsp;·&nbsp;' with the blanks the page has around it (:211).
const char* const kHold = "hold: hear  \xC2\xB7  dbl-click: take  \xC2\xB7  ";

const juce::Colour kThumbRule { 0xff1c1c1c };
const juce::Colour kThumbInk { 0xff333333 };
const juce::Colour kHeld { 0xff00ffa2 };
} // namespace

FamilyPanel::FamilyPanel (UiContext& c) : UiPart (c)
{
    for (int i = 0; i < kSlots; ++i)
        prevPresent_[static_cast<std::size_t> (i)] = ctx.snap().family[static_cast<std::size_t> (i)].present;
    ctx.animator.addOnFrame (this);
    subs += ctx.onSnapshot.connect ([this] { onNewSnapshot(); });
}

FamilyPanel::~FamilyPanel()
{
    ctx.animator.want (this, false);
    ctx.animator.removeOnFrame (this);
}

bool FamilyPanel::handleKey (const juce::KeyPress&)
{
    return false;
}

juce::Rectangle<int> FamilyPanel::zone() const noexcept
{
    return getLocalBounds();
}

bool FamilyPanel::hitTest (int x, int y)
{
    return zone().contains (x, y);
}

// ---- geometry --------------------------------------------------------------------------------------------------------

juce::Rectangle<float> FamilyPanel::slotRect (int i) noexcept
{
    return { static_cast<float> (kSlotsX + (i % kCols) * (kSlotW + kGap)), static_cast<float> (kSlotsY + (i / kCols) * (kSlotH + kGap)),
             static_cast<float> (kSlotW), static_cast<float> (kSlotH) };
}

int FamilyPanel::slotAt (juce::Point<float> p) noexcept
{
    for (int i = 0; i < kSlots; ++i)
        if (slotRect (i).contains (p))
            return i;
    return -1;
}

juce::Rectangle<float> FamilyPanel::litterRect() noexcept
{
    return { kLitterX - 2.0f, 6.0f, monoWidth (10, 11.0f) + 4.0f, 18.0f };
}

bool FamilyPanel::isTaken (int i) const noexcept
{
    if (i < 0 || i >= kSlots)
        return false;
    const auto& fam = ctx.snap().family;
    if (fam[static_cast<std::size_t> (i)].present)
        return false;
    if (takenMark_[static_cast<std::size_t> (i)])
        return true;
    return std::any_of (fam.begin(), fam.end(), [] (const FamilySlot& s) { return s.present; });   // a litter is there: the hole is a taken child
}

float FamilyPanel::appearProgress (int i) const noexcept
{
    if (! appearing_)
        return 1.0f;
    const double t = (ctx.animator.nowMs() - appearStart_ - static_cast<double> (i) * kStaggerMs) / kAppearMs;
    if (t <= 0.0)
        return 0.0f;
    if (t >= 1.0)
        return 1.0f;
    return cubicBezierEase (0.2f, 0.8f, 0.3f, 1.0f, static_cast<float> (t));
}

// ---- the litter appears ----------------------------------------------------------------------------------------------

void FamilyPanel::onNewSnapshot()
{
    const auto& fam = ctx.snap().family;
    bool again = false;
    for (std::size_t i = 0; i < fam.size(); ++i)
    {
        if (fam[i].present)
        {
            again = again || ! prevPresent_[i];     // an empty slot has a child again: a new litter
            takenMark_[i] = false;
        }
        prevPresent_[i] = fam[i].present;
    }
    if (again || litterPending_)
    {
        litterPending_ = false;
        startAppear();
    }
    repaint();
}

void FamilyPanel::startAppear()
{
    if (motionReduced())
        return;
    appearing_ = true;
    appearStart_ = ctx.animator.nowMs();
    ctx.animator.want (this, true);
}

void FamilyPanel::onFrame (double now)
{
    if (! appearing_)
    {
        ctx.animator.want (this, false);
        return;
    }
    if (now - appearStart_ >= static_cast<double> (kSlots - 1) * kStaggerMs + kAppearMs)
    {
        appearing_ = false;
        ctx.animator.want (this, false);
    }
    repaint (juce::Rectangle<int> (kSlotsX - 2, kSlotsY - 12, 4 * (kSlotW + kGap) + 4, 2 * (kSlotH + kGap) + 20));
}

// ---- the mouse -------------------------------------------------------------------------------------------------------

void FamilyPanel::mouseMove (const juce::MouseEvent& e)
{
    const int i = slotAt (e.position);
    const bool lit = litterRect().contains (e.position);
    if (i != hover_ || lit != litterHover_)
    {
        hover_ = i;
        litterHover_ = lit;
        setMouseCursor (i >= 0 || lit ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void FamilyPanel::mouseExit (const juce::MouseEvent&)
{
    if (hover_ != -1 || litterHover_)
    {
        hover_ = -1;
        litterHover_ = false;
        repaint();
    }
}

void FamilyPanel::mouseDown (const juce::MouseEvent& e)
{
    held_ = -1;
    litterDown_ = false;
    if (! e.mods.isLeftButtonDown())                       // if (e.button || !family[i]) return (:1397)
        return;
    litterDown_ = litterRect().contains (e.position);
    const int i = slotAt (e.position);
    if (i < 0 || ! ctx.snap().family[static_cast<std::size_t> (i)].present)
        return;
    held_ = i;
    ctx.post (cmd::Audition { i, true });                  // A = view (family[i]); the loop plays while it is held
    repaint();
}

void FamilyPanel::mouseUp (const juce::MouseEvent& e)
{
    const int i = held_;
    held_ = -1;
    if (i >= 0)
    {
        ctx.post (cmd::Audition { i, false });             // back to the main beat
        repaint();
    }
    if (litterDown_ && litterRect().contains (e.position))
    {
        litterPending_ = ctx.snap().hasSource;             // the next snapshot is the new litter: its slots appear one by one
        ctx.post (cmd::NewLitter {});
        ctx.say ("eight new children");
    }
    litterDown_ = false;
}

void FamilyPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = slotAt (e.position);
    if (i < 0 || ! e.mods.isLeftButtonDown() || ! ctx.snap().family[static_cast<std::size_t> (i)].present)
        return;
    takenMark_[static_cast<std::size_t> (i)] = true;
    ctx.post (cmd::TakeChild { i });                       // before (); morph (); R = family[i]; family[i] = null; dirtyP() (:1413)
    ctx.say ("took child " + juce::String (i + 1));
}

// ---- painting --------------------------------------------------------------------------------------------------------

void FamilyPanel::paintThumb (juce::Graphics& g, const UiSnapshot& s, int i)
{
    const FamilySlot& slot = s.family[static_cast<std::size_t> (i)];
    if (! slot.present || slot.pat == nullptr || s.main == nullptr)
    {
        if (isTaken (i))
        {
            g.setColour (kThumbInk);
            g.setFont (mono (9.0f));
            g.drawSingleLineText ("taken", 45, 32, juce::Justification::horizontallyCentred);
        }
        return;
    }

    const tt::Pattern& pat = *slot.pat;
    constexpr float rh = 36.0f / 5.0f;
    g.setColour (kThumbRule);                      // bar lines; a hit starts at its step's line and never left of it, as on the stage
    for (int b = 0; b <= s.S.bars; ++b)
        g.fillRect (static_cast<float> (tt::jsRound (6.0 + static_cast<double> (b) / s.S.bars * 80.0)) - 1.0f, 9.0f, 1.0f, 38.0f);
    if (pat.dur <= 0.0)
        return;
    for (int l = 0; l < 5; ++l)
    {
        const auto ul = static_cast<std::size_t> (l);
        if (s.main->pools[ul].empty())
            continue;
        const float alpha = s.S.lanes[ul].lock ? 0.35f : 0.95f;
        const juce::Colour c = laneColour (l);
        for (const tt::Hit& h : pat.lanes[ul].hits)
        {
            const float x = static_cast<float> (6.0 + std::max (h.t, h.s * pat.sd) / pat.dur * 80.0);
            const float w = h.roll != 0 ? 0.7f : h.sub == 2 ? 1.0f : 1.4f;
            const juce::Rectangle<float> r (x, 11.0f + static_cast<float> (l) * rh, w, rh - 2.0f);
            g.setColour (c.withAlpha (alpha * 0.22f));         // shadowBlur 3
            g.fillRect (r.expanded (1.0f));
            g.setColour (c.withAlpha (alpha));
            g.fillRect (r);
        }
    }
}

void FamilyPanel::paintSlot (juce::Graphics& g, const UiSnapshot& s, int i)
{
    const juce::Rectangle<float> r = slotRect (i);
    const bool held = held_ == i || s.heldChild == i;
    const float p = appearProgress (i);
    if (p <= 0.0f)
        return;                                             // not its turn yet (fill: 'backwards')

    const juce::Graphics::ScopedSaveState state (g);
    if (p < 1.0f)
    {
        const float k = kFrom + (1.0f - kFrom) * p;
        g.addTransform (juce::AffineTransform::scale (k, k, r.getCentreX(), r.getCentreY()).followedBy (
            juce::AffineTransform::translation (0.0f, kRise * (1.0f - p))));   // translateY first of the keyframe, then scale about the centre
        g.beginTransparencyLayer (p);
    }

    if (held)
    {
        paintBarGlow (g, r, kHeld);                         // box-shadow: 0 0 10px rgba(0,255,162,.35)
        g.setColour (juce::Colours::black);
        g.fillRect (r);
        g.setColour (kHeld);
        g.drawRect (r.expanded (1.0f), 1.0f);               // outline: 1px solid #00ffa2
    }
    else
    {
        juce::Path box;
        box.addRectangle (r.expanded (1.0f));
        juce::Path dashed;
        const float dashes[] { 3.0f, 3.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, box, dashes, 2);
        g.setColour (hover_ == i ? juce::Colour (0xff4a4a4a) : grey::line);
        g.fillPath (dashed);
    }

    {
        const juce::Graphics::ScopedSaveState inner (g);
        g.addTransform (juce::AffineTransform::translation (r.getX(), r.getY()));
        paintThumb (g, s, i);
    }
    g.setColour (grey::t3);                                 // .k: left 5, top 4, 9 px
    g.setFont (mono (9.0f));
    g.drawSingleLineText (juce::String (i + 1), juce::roundToInt (r.getX() + 5.0f),
                          juce::roundToInt (r.getY() + 4.0f + 0.86f * 9.0f), juce::Justification::left);
    if (p < 1.0f)
        g.endTransparencyLayer();
}

void FamilyPanel::paint (juce::Graphics& g)
{
    const UiSnapshot& s = ctx.snap();

    g.setFont (mono (12.0f));
    g.setColour (grey::t1);
    g.drawSingleLineText ("family", static_cast<int> (kPadX), juce::roundToInt (kHeadBaseline), juce::Justification::left);
    g.setFont (mono (10.0f));
    g.setColour (grey::t3);
    g.drawSingleLineText (juce::String::fromUTF8 (kHold), static_cast<int> (kHintX), juce::roundToInt (kHeadBaseline), juce::Justification::left);
    g.setFont (mono (11.0f));
    g.setColour (litterHover_ ? grey::t1 : grey::t2);       // #bLitter
    g.drawSingleLineText ("new litter", static_cast<int> (kLitterX), juce::roundToInt (kHeadBaseline), juce::Justification::left);

    for (int i = 0; i < kSlots; ++i)
        paintSlot (g, s, i);

    g.setFont (mono (10.0f));
    g.setColour (grey::t3);
    g.drawSingleLineText (juce::String::fromUTF8 ("the stage shows what you hear \xC2\xB7 drag on it to draw a curve"), static_cast<int> (kPadX),
                          juce::roundToInt (baselineIn (kHintTop, 14.0f, 10.0f)), juce::Justification::left);
}

} // namespace tt::plugin::ui
