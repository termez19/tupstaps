#include "plugin/ui/CurveLayer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

#include "core/grid.h"
#include "core/jsmath.h"
#include "plugin/ui/Controls.h"
#include "plugin/ui/StageGeom.h"
#include "plugin/ui/Theme.h"

namespace tt::plugin::ui
{

namespace
{
constexpr CurveId kAll[3] = { CurveId::density, CurveId::offbeat, CurveId::repeat };

// The three strokes of the chosen curve (index.html:597-600): halo, glow, core (the core is mixed 30% to white).
constexpr GlowRecipe kCurveRecipe { { { { 14.0f, 4.0f, 0.25f, 0.0f }, { 6.0f, 2.0f, 0.6f, 0.0f }, { 2.0f, 1.2f, 1.0f, 0.3f } } }, 3 };
// The same under a hand: no wide halo, the blur of the whole stage image would cost a frame at every move.
constexpr GlowRecipe kCurveLiveRecipe { { { { 6.0f, 2.0f, 0.6f, 0.0f }, { 2.0f, 1.2f, 1.0f, 0.3f }, { 0.0f, 0.0f, 0.0f, 0.0f } } }, 2 };

const juce::Colour kStrokeColour { 0xffe6e6e6 };     // the stroke of the pen (index.html:620)

const std::vector<CurvePt>& curveOf (const tt::State& S, CurveId id) noexcept
{
    switch (id)
    {
        case CurveId::density: return S.curves.density;
        case CurveId::offbeat: return S.curves.offbeat;
        case CurveId::repeat:  return S.curves.repeat;
    }
    return S.curves.density;
}

bool same (const std::vector<CurvePt>& a, const std::vector<CurvePt>& b) noexcept
{
    if (a.size() != b.size())
        return false;
    return a.empty() || std::memcmp (a.data(), b.data(), a.size() * sizeof (CurvePt)) == 0;   // bit for bit: they come from one vector
}

std::uint64_t hashPts (const std::vector<CurvePt>& pts) noexcept
{
    std::uint64_t h = 1469598103934665603ull;
    auto mix = [&h] (double v) {
        std::uint64_t u = 0;
        std::memcpy (&u, &v, sizeof u);
        h = (h ^ u) * 1099511628211ull;
    };
    for (const CurvePt& p : pts)
    {
        mix (p.x);
        mix (p.y);
    }
    return h;
}

juce::Path pathOf (const std::vector<CurvePt>& pts)
{
    juce::Path path;
    bool first = true;
    for (const CurvePt& p : pts)
    {
        const auto q = CurveLayer::dotPos (p);
        if (first)
            path.startNewSubPath (q);
        else
            path.lineTo (q);
        first = false;
    }
    return path;
}

// The page's ix and iy.
double ix (float px) noexcept { return stage::xToLoop (static_cast<double> (px)); }
double iy (float py) noexcept { return stage::yToValue (static_cast<double> (py)); }

}

// ---- the stage ---------------------------------------------------------------------------------------------------

CurveLayer::CurveLayer (UiContext& c) : UiPart (c)
{
    subs += ctx.onSnapshot.connect ([this] { onSnapshot(); });
}

juce::Rectangle<int> CurveLayer::zone() const noexcept
{
    return { 74, 36, 1148, 208 };
}

bool CurveLayer::hitTest (int x, int y)
{
    return stage::inCurveZone (x, y);
}

juce::Point<float> CurveLayer::dotPos (const CurvePt& p) noexcept
{
    return { static_cast<float> (stage::loopToX (p.x)), static_cast<float> (stage::valueToY (p.y)) };
}

const std::vector<CurvePt>& CurveLayer::points (CurveId id) const
{
    if (drag_ && drag_->dot.curve == id)
        return drag_->pts;
    if (sketch_ && sketch_->curve == id)
        return sketch_->live;
    if (hold_ && hold_->curve == id)
        return hold_->pts;
    return curveOf (ctx.snap().S, id);
}

int CurveLayer::stepsNow() const
{
    const Products* m = ctx.snap().current();
    return m != nullptr ? m->pat.steps : 0;
}

juce::String CurveLayer::stepName (int s)
{
    return juce::String (s / 16 + 1) + "." + juce::String (s % 16 / 4 + 1) + "." + juce::String (s % 4 + 1);
}

std::optional<CurveLayer::Dot> CurveLayer::dotAt (juce::Point<float> p) const
{
    const CurveId sel = ctx.ui().curve;
    // the chosen curve first, then the others in the page's order (density, offbeat, repeat)
    CurveId rest[2];
    int n = 0;
    for (CurveId k : kAll)
        if (k != sel)
            rest[n++] = k;
    const CurveId walk[3] = { sel, rest[0], rest[1] };
    for (CurveId k : walk)
    {
        const auto& pts = points (k);
        for (std::size_t i = 0; i < pts.size(); ++i)
            if (dotPos (pts[i]).getDistanceFrom (p) < kHitR)
                return Dot { k, static_cast<int> (i) };
    }
    return std::nullopt;
}

std::optional<CurveId> CurveLayer::nearCurve (juce::Point<float> p) const
{
    std::optional<CurveId> best;
    double bd = static_cast<double> (kHitR);
    for (CurveId k : kAll)
    {
        const double v = tt::evalCurve (points (k), ix (p.x));
        const double d = std::abs (stage::valueToY (v) - static_cast<double> (p.y));
        if (d < bd)
        {
            bd = d;
            best = k;
        }
    }
    return best;
}

// ---- the snapshot ------------------------------------------------------------------------------------------------

void CurveLayer::onSnapshot()
{
    if (hold_ && ! drag_ && ! sketch_ && ! ctx.snap().inGesture)
    {
        if (same (hold_->pts, curveOf (ctx.snap().S, hold_->curve)) || ++hold_->quiet >= 2)
            hold_.reset();
    }
    repaint();
}

// ---- painting ----------------------------------------------------------------------------------------------------

void CurveLayer::drawCurve (juce::Graphics& g, CurveId k, bool sel)
{
    const auto& pts = points (k);
    if (pts.size() < 2)
        return;
    const juce::Path path = pathOf (pts);
    const juce::Colour c = curveColour (k);
    if (sel)
    {
        const bool live = (drag_ && drag_->dot.curve == k) || (sketch_ && sketch_->curve == k);
        glow_.draw (g, path, c, live ? kCurveLiveRecipe : kCurveRecipe, hashPts (pts) ^ (live ? 0x9e3779b97f4a7c15ull : 0));
        return;
    }
    // globalAlpha 0.4, 1 px, dashes 3 and 4, round joints and caps (index.html:603)
    const float dashes[] = { 3.0f, 4.0f };
    juce::Path dashed;
    juce::PathStrokeType (1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createDashedStroke (dashed, path, dashes, 2);
    g.setColour (c.withAlpha (0.4f));
    g.fillPath (dashed);
}

void CurveLayer::drawDots (juce::Graphics& g, CurveId k, bool sel)
{
    const auto& pts = points (k);
    const juce::Colour c = curveColour (k);
    for (std::size_t i = 0; i < pts.size(); ++i)
    {
        const auto q = dotPos (pts[i]);
        const bool hot = hover_ && hover_->curve == k && hover_->index == static_cast<int> (i);
        const bool held = drag_ && drag_->dot.curve == k && drag_->dot.index == static_cast<int> (i);
        if (sel)
        {
            const float r = held ? 4.5f : 3.5f;
            // shadowBlur 10 around the dot: a soft round halo
            juce::ColourGradient halo (c.withAlpha (0.55f), q.x, q.y, c.withAlpha (0.0f), q.x + r + 11.0f, q.y, true);
            halo.addColour (r / (r + 11.0f), c.withAlpha (0.5f));
            g.setGradientFill (halo);
            g.fillEllipse (q.x - r - 11.0f, q.y - r - 11.0f, 2 * (r + 11.0f), 2 * (r + 11.0f));
            g.setColour (mixWhite (c, held || hot ? 0.8f : 0.35f));
            g.fillEllipse (q.x - r, q.y - r, 2 * r, 2 * r);
            if (held || hot)
            {
                g.setColour (mixWhite (c, 0.5f));
                g.drawEllipse (q.x - 8.0f, q.y - 8.0f, 16.0f, 16.0f, 1.0f);
            }
        }
        else
        {
            g.setColour (c.withAlpha (0.6f));
            g.fillEllipse (q.x - 2.0f, q.y - 2.0f, 4.0f, 4.0f);
        }
    }
    if (sel && ! pts.empty())
    {
        const auto q = dotPos (pts.front());
        const juce::String name = curveName (k);
        g.setFont (mono (10.0f));
        g.setColour (c);
        g.drawText (name, juce::Rectangle<float> (q.x + 8.0f, q.y - 6.0f - 10.0f, monoWidth (name.length(), 10.0f) + 2.0f, 10.0f),
                    juce::Justification::centredLeft, false);
    }
}

void CurveLayer::paint (juce::Graphics& g)
{
    const CurveId sel = ctx.ui().curve;

    if (drag_ && drag_->st.snapped)      // the line the dot is held on (index.html:592-595)
    {
        const float x = std::round (static_cast<float> (stage::loopToX (drag_->pts[static_cast<std::size_t> (drag_->dot.index)].x))) + 0.5f;
        juce::Path line, dashed;
        line.startNewSubPath (x, static_cast<float> (stage::WY0) - 6.0f);
        line.lineTo (x, static_cast<float> (stage::LAST));
        const float dashes[] = { 2.0f, 3.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, line, dashes, 2);
        g.setColour (curveColour (drag_->dot.curve).withAlpha (0.45f));
        g.fillPath (dashed);
    }

    // the chosen curve is drawn last (index.html:597)
    for (CurveId k : kAll)
        if (k != sel)
        {
            drawCurve (g, k, false);
            drawDots (g, k, false);
        }
    drawCurve (g, sel, true);
    drawDots (g, sel, true);

    if (sketch_)
    {
        juce::Path path;
        bool first = true;
        for (const CurvePt& p : sketch_->sketch.raw)
        {
            const auto q = dotPos (p);
            if (first)
                path.startNewSubPath (q);
            else
                path.lineTo (q);
            first = false;
        }
        const float dashes[] = { 2.0f, 3.0f };
        juce::Path dashed;
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, path, dashes, 2);
        g.setColour (kStrokeColour.withAlpha (0.5f));
        g.fillPath (dashed);
    }
}

// ---- the mouse ---------------------------------------------------------------------------------------------------

void CurveLayer::updateCursor (juce::Point<float> p)
{
    if (drag_)
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    else if (dotAt (p))
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);      // 'grab'
    else
        setMouseCursor (juce::MouseCursor::CrosshairCursor);
}

// setReadout of the page (index.html:650-656)
void CurveLayer::hoverReadout (float x)
{
    const int steps = stepsNow();
    if (steps <= 0 || x < static_cast<float> (stage::TL) || x > static_cast<float> (stage::TR))
    {
        ctx.setReadout ({});
        return;
    }
    const double u = ix (x);
    const int s = std::min (steps - 1, static_cast<int> (std::floor (u * steps)));
    auto v = [&] (CurveId k) { return juce::String (static_cast<int> (tt::jsRound (tt::evalCurve (points (k), u) * 100.0))) + "%"; };
    RichText t;
    auto add = [&t] (const juce::String& label, const juce::String& value) {
        t.push_back ({ label, grey::t3 });
        t.push_back ({ value, grey::t1 });
    };
    add ("bar ", juce::String (s / 16 + 1) + "." + juce::String (s % 16 + 1));
    add ("   density ", v (CurveId::density));
    add ("   offbeat ", v (CurveId::offbeat));
    add ("   repeat ", v (CurveId::repeat));
    ctx.setReadout (std::move (t));
}

void CurveLayer::mouseMove (const juce::MouseEvent& e)
{
    if (drag_ || sketch_)
        return;
    const auto p = e.position;
    hoverReadout (p.x);
    const auto h = dotAt (p);
    if (h != hover_)
    {
        hover_ = h;
        repaint();
    }
    updateCursor (p);
}

void CurveLayer::mouseExit (const juce::MouseEvent&)
{
    if (drag_ || sketch_)
        return;
    const bool had = hover_.has_value();
    hover_.reset();
    ctx.setReadout ({});
    if (had)
        repaint();
}

void CurveLayer::abortLocal()
{
    drag_.reset();
    sketch_.reset();
}

void CurveLayer::mouseDown (const juce::MouseEvent& e)
{
    abortLocal();
    hold_.reset();
    if (! e.mods.isLeftButtonDown() || ctx.snap().current() == nullptr)       // if (e.button !== 0 || !M) return (:736)
        return;
    const auto p = e.position;
    const tt::State& S = ctx.snap().S;

    if (const auto h = dotAt (p))
    {
        ctx.setCurve (h->curve);
        DragState d;
        d.dot = *h;
        d.pts = curveOf (S, h->curve);
        d.st = tt::dragStart (d.pts, h->index, ix (p.x), iy (p.y));
        drag_ = std::move (d);
        hover_ = h;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        repaint();
        return;
    }
    if (! stage::inCurveZone (p.x, p.y))
        return;
    if (const auto k = nearCurve (p); k && *k != ctx.ui().curve)
    {
        ctx.setCurve (*k);                                      // a press near another curve only chooses it (:768)
        return;
    }
    SketchState s;
    s.curve = ctx.ui().curve;
    s.sketch.orig = curveOf (S, s.curve);
    s.sketch.raw = { { ix (p.x), iy (p.y) } };
    s.sketch.free = ! tt::snapOn (ctx.ui().snap, e.mods.isShiftDown());
    s.live = s.sketch.orig;
    sketch_ = std::move (s);
    repaint();
}

void CurveLayer::dragTo (juce::Point<float> p, bool shift)
{
    DragState& d = *drag_;
    const tt::State& S = ctx.snap().S;
    if (! d.began)
    {
        ctx.beginGesture();
        d.began = true;
    }
    tt::dragMove (d.pts, d.st, ix (p.x), iy (p.y), S.bars, ctx.ui().snap, shift);
    const CurvePt& q = d.pts[static_cast<std::size_t> (d.dot.index)];
    ctx.post (cmd::MovePoint { d.dot.curve, d.dot.index, q.x, q.y });

    const int steps = std::max (1, stepsNow());
    const int st = std::min (steps - 1, static_cast<int> (tt::jsRound (q.x * steps)));
    const bool inner = d.dot.index > 0 && d.dot.index < static_cast<int> (d.pts.size()) - 1;
    RichText t;
    t.push_back ({ juce::String (curveName (d.dot.curve)) + " " + juce::String (static_cast<int> (tt::jsRound (q.y * 100.0))) + "%",
                   curveColour (d.dot.curve) });
    t.push_back ({ " at ", grey::t3 });
    t.push_back ({ stepName (st), grey::t1 });
    t.push_back ({ "   ", grey::t3 });
    if (d.st.snapped)
    {
        t.push_back ({ "snap ", grey::t3 });
        t.push_back ({ juce::String (ctx.ui().snap), grey::t1 });
    }
    else
    {
        t.push_back ({ inner ? "free" : "the end dots only move up and down", grey::t3 });
    }
    ctx.setReadout (std::move (t));
    repaint();
}

void CurveLayer::sketchTo (juce::Point<float> p, bool shift)
{
    SketchState& s = *sketch_;
    const tt::State& S = ctx.snap().S;
    s.sketch.free = ! tt::snapOn (ctx.ui().snap, shift);
    s.sketch.raw.push_back ({ ix (p.x), iy (p.y) });
    ctx.emitStrokePoint (p, curveColour (s.curve));
    s.live = tt::applySketch (s.sketch, S.bars, ctx.ui().snap).value_or (s.sketch.orig);
    if (static_cast<int> (s.sketch.raw.size()) >= kMinStroke)
    {
        if (! s.began)
        {
            ctx.beginGesture();
            s.began = true;
        }
        ctx.post (cmd::ApplySketch { s.curve, s.sketch, ctx.ui().snap });
    }
    repaint();
}

void CurveLayer::mouseDrag (const juce::MouseEvent& e)
{
    if (drag_)
        dragTo (e.position, e.mods.isShiftDown());
    else if (sketch_)
        sketchTo (e.position, e.mods.isShiftDown());
}

// The curve the gesture made stays on the screen until the snapshot says the same (or has come twice without it).
void CurveLayer::finish (CurveId k, std::vector<CurvePt> pts)
{
    ctx.endGesture();
    if (! ctx.snap().inGesture && same (pts, curveOf (ctx.snap().S, k)))
        return;
    hold_ = Hold { k, std::move (pts), 0 };
}

void CurveLayer::mouseUp (const juce::MouseEvent& e)
{
    if (drag_)
    {
        DragState d = std::move (*drag_);
        drag_.reset();
        if (d.began)
            finish (d.dot.curve, std::move (d.pts));
        updateCursor (e.position);
        repaint();
    }
    else if (sketch_)
    {
        SketchState s = std::move (*sketch_);
        sketch_.reset();
        if (s.began)                                  // fewer than 3 points: nothing was posted (index.html:777)
            finish (s.curve, std::move (s.live));
        repaint();
    }
}

void CurveLayer::mouseDoubleClick (const juce::MouseEvent& e)
{
    abortLocal();
    if (e.mods.isPopupMenu())
        return;
    const auto p = e.position;
    const tt::State& S = ctx.snap().S;

    if (const auto h = dotAt (p))
    {
        const int n = static_cast<int> (curveOf (S, h->curve).size());
        if (h->index == 0 || h->index == n - 1)
        {
            ctx.say ("the first and the last dot stay");
            return;
        }
        ctx.post (cmd::RemovePoint { h->curve, h->index });
        hover_.reset();
        repaint();
        return;
    }
    if (! stage::inCurveZone (p.x, p.y))
        return;
    const CurveId k = ctx.ui().curve;
    const auto& pts = curveOf (S, k);
    if (pts.size() >= tt::kMaxCurvePoints)
    {
        ctx.say ("8 dots at most");
        return;
    }
    const bool shift = e.mods.isShiftDown();
    const bool snapped = tt::snapOn (ctx.ui().snap, shift);
    double nx = snapped ? tt::snapX (ix (p.x), S.bars, ctx.ui().snap) : ix (p.x);
    if (! tt::freeX (pts, nx))                                  // a dot is on this line already (:795); the walk is bounded
    {
        ctx.say ("no room for a dot here");
        return;
    }
    ctx.post (cmd::AddPoint { k, ix (p.x), iy (p.y), ctx.ui().snap, shift });
    if (snapped)
    {
        const int steps = std::max (1, stepsNow());
        ctx.say (juce::String (curveName (k)) + ": a dot at " + stepName (std::min (steps - 1, static_cast<int> (tt::jsRound (nx * steps))))
                 + " (snap " + juce::String (ctx.ui().snap) + ")");
    }
}

bool CurveLayer::handleKey (const juce::KeyPress& k)
{
    // Escape drops a stroke in the making (index.html:1620); the key goes on to the others.
    if (k == juce::KeyPress::escapeKey && sketch_)
    {
        const bool began = sketch_->began;
        sketch_.reset();
        if (began)
            ctx.cancelGesture();
        repaint();
    }
    return false;
}

} // namespace tt::plugin::ui
