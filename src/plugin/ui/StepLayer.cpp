#include "plugin/ui/StepLayer.h"

#include <cmath>

#include "core/tables.h"
#include "plugin/ui/LaneGlyphs.h"
#include "plugin/ui/Theme.h"

namespace tt::plugin::ui
{

namespace
{
double jsRoundPos (double v) noexcept { return std::floor (v + 0.5); }

juce::String laneName (int lane)
{
    const auto n = tt::kLaneNameViews[static_cast<std::size_t> (lane)];
    return juce::String (n.data(), n.size());
}
} // namespace

StepLayer::StepLayer (UiContext& c) : UiPart (c)
{
    subs += ctx.onSnapshot.connect (
        [this]
        {
            // the cell under the pointer says what a click does now (the page waits for the next move; a stale line would lie)
            if (hover_ && hover_->step < stepsNow())
                ctx.setReadout (readoutFor (hover_->lane, hover_->step));
            repaint();
        });
}

bool StepLayer::handleKey (const juce::KeyPress&)
{
    return false;
}

juce::Rectangle<int> StepLayer::zone() const noexcept
{
    return { 0, static_cast<int> (stage::LY0), static_cast<int> (stage::TR), static_cast<int> (stage::LAST - stage::LY0) };
}

bool StepLayer::hitTest (int x, int y)
{
    return zone().contains (x, y);
}

// ---- the beat under the hand ---------------------------------------------------------------------------------------

// M of the page is the main beat (laneAt, stepOn: index.html:643-648, :734).
int StepLayer::stepsNow() const
{
    const Products* m = ctx.snap().main.get();
    return m != nullptr ? m->pat.steps : 0;
}

bool StepLayer::stepOn (int lane, int step) const
{
    const Products* m = ctx.snap().main.get();
    if (m == nullptr || lane < 0 || lane >= tt::kLanes)
        return false;
    const auto& ln = m->pat.lanes[static_cast<std::size_t> (lane)];
    if (step >= 0 && static_cast<std::size_t> (step) < ln.on.size() && ln.on[static_cast<std::size_t> (step)] != 0)
        return true;
    for (const auto& h : ln.hits)
        if (h.s == step)
            return true;
    return false;
}

stage::Cell StepLayer::cellAt (juce::Point<float> p) const
{
    const int steps = stepsNow();
    if (steps <= 0)
        return {};
    return stage::cellAt (p.x, p.y, steps);
}

juce::String StepLayer::stepName (int s)
{
    return juce::String (s / 16 + 1) + "." + juce::String (s % 16 / 4 + 1) + "." + juce::String (s % 4 + 1);
}

// ---- readout and hover ---------------------------------------------------------------------------------------------

// index.html:727: <b hue>lane</b> <b>bar.beat.step</b> yours: on | yours: off | on | off   click: <b>on|off</b>  shift: free
RichText StepLayer::readoutFor (int lane, int step) const
{
    const auto& forced = ctx.snap().S.forced;
    const int f = forced[static_cast<std::size_t> (lane)][static_cast<std::size_t> (step)];
    const bool on = stepOn (lane, step);
    RichText t;
    t.push_back ({ laneName (lane), laneColour (lane) });
    t.push_back ({ " ", grey::t3 });
    t.push_back ({ stepName (step), grey::t1 });
    t.push_back ({ juce::String (" ") + (f == 1 ? "yours: on" : f == 0 ? "yours: off" : on ? "on" : "off") + "   click: ", grey::t3 });
    t.push_back ({ on ? "off" : "on", grey::t1 });
    if (f == 0 || f == 1)
        t.push_back ({ "   shift: free", grey::t3 });
    return t;
}

void StepLayer::setHover (std::optional<stage::Cell> cell)
{
    if (cell && (cell->label || cell->lane < 0))
        cell.reset();
    const auto same = [] (const std::optional<stage::Cell>& a, const std::optional<stage::Cell>& b)
    {
        return a.has_value() == b.has_value() && (! a || (a->lane == b->lane && a->step == b->step));
    };
    if (same (hover_, cell))
        return;
    hover_ = cell;
    repaint();
}

void StepLayer::updateCursor (juce::Point<float> p)
{
    setMouseCursor (cellAt (p) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void StepLayer::mouseMove (const juce::MouseEvent& e)
{
    const auto c = cellAt (e.position);
    setHover (c.operator bool() && ! c.label ? std::optional<stage::Cell> (c) : std::nullopt);
    if (c && ! c.label)
        ctx.setReadout (readoutFor (c.lane, c.step));
    else
        ctx.setReadout ({});
    updateCursor (e.position);
}

void StepLayer::mouseExit (const juce::MouseEvent&)
{
    setHover (std::nullopt);
    ctx.setReadout ({});
}

// ---- the press -----------------------------------------------------------------------------------------------------

void StepLayer::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isLeftButtonDown() || e.mods.isPopupMenu())
        return;
    const auto c = cellAt (e.position);
    if (c)
        press (c, e.mods.isShiftDown(), e.mods.isAltDown());
}

// index.html:746-766
void StepLayer::press (stage::Cell cell, bool shift, bool alt)
{
    const int lane = cell.lane;
    if (cell.label)
    {
        // the lock of the lane: its own undo step (before(); lock = !lock)
        const bool locked = ! ctx.snap().S.lanes[static_cast<std::size_t> (lane)].lock;
        ctx.post (cmd::SetLaneParam { lane, LaneParam::lock, locked ? 1.0 : 0.0 });
        ctx.say (laneName (lane) + ": " + (locked ? "locked, the dice leave it alone" : "free"));
        return;
    }
    const int step = cell.step;
    if (alt)
    {
        ctx.post (cmd::ShotHit { lane, step });   // the hit of the step as it plays (nothing when the step has no hit)
        return;
    }
    const juce::String what = laneName (lane) + " " + stepName (step);
    const int f = ctx.snap().S.forced[static_cast<std::size_t> (lane)][static_cast<std::size_t> (step)];
    const bool free = f != 0 && f != 1;
    if (shift)
    {
        if (free)
        {
            ctx.say (what + " is free already");
            return;
        }
        ctx.post (cmd::StepClick { lane, step, true });
        ctx.say (what + ": free, the groove decides");
        return;
    }
    const bool nowOn = stepOn (lane, step);
    ctx.post (cmd::StepClick { lane, step, false });
    ctx.say (what + ": " + (nowOn ? "off" : "on") + " (shift-click: free again)");
}

// ---- painting ------------------------------------------------------------------------------------------------------

// The cell a click would toggle (index.html:586-591): a wash, an outline and a tick under the last lane.
void StepLayer::paint (juce::Graphics& g)
{
    const int steps = stepsNow();
    if (! hover_ || steps <= 0 || hover_->step >= steps || hover_->lane < 0 || hover_->lane >= stage::kLaneCount)
        return;
    const double sw = stage::TW / steps;
    const double x0 = jsRoundPos (stage::TL + hover_->step * sw), x1 = jsRoundPos (stage::TL + (hover_->step + 1) * sw);
    const double y0 = stage::LY0 + hover_->lane * stage::LH;
    const juce::Colour hue = laneColour (hover_->lane);
    const auto fx = static_cast<float> (x0 + 1), fy = static_cast<float> (y0 + 1);
    const auto fw = static_cast<float> (x1 - x0 - 1), fh = static_cast<float> (stage::LH - 1);
    g.setColour (hue.withAlpha (0.16f));
    g.fillRect (fx, fy, fw, fh);
    g.setColour (hue.withAlpha (0.7f));
    g.drawRect (juce::Rectangle<float> (fx, fy, fw, fh), 1.0f);
    g.setColour (hue.withAlpha (0.5f));
    g.fillRect (fx, static_cast<float> (stage::LAST + 1), fw, 2.0f);
}

} // namespace tt::plugin::ui
