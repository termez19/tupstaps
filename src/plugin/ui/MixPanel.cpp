#include "plugin/ui/MixPanel.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "core/jsmath.h"
#include "core/tables.h"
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

juce::String str (std::string_view s)
{
    return juce::String::fromUTF8 (s.data(), static_cast<int> (s.size()));
}

// pct of the page (:1148): Math.round(v * 100) + '%'.
juce::String pct (double v)
{
    return juce::String (static_cast<int> (tt::jsRound (v * 100.0))) + "%";
}

// A JS number as text: whole numbers without a point, the rest with the digits they need.
juce::String jsNumber (double v)
{
    char buf[40];
    if (v == std::floor (v) && std::abs (v) < 1e15)
        std::snprintf (buf, sizeof buf, "%.0f", v == 0.0 ? 0.0 : v);
    else
        std::snprintf (buf, sizeof buf, "%.15g", v);
    return buf;
}

double laneGain (const tt::LaneState& L) noexcept   // index.html:430
{
    return L.mute ? 0.0 : std::pow (10.0, L.db / 20.0);
}

// The lock of the page (LOCK_SVG, :270): a body 8 x 6 and a shackle in a 10 x 12 box.
const juce::Path& lockBody()
{
    static const juce::Path p = []
    {
        juce::Path b;
        b.addRoundedRectangle (1.0f, 5.5f, 8.0f, 6.0f, 1.0f);
        return b;
    }();
    return p;
}

const juce::Path& lockShackle()
{
    static const juce::Path p = parseSvgPath ("M3 5.5 L3 3.5 C3 1 7 1 7 3.5 L7 5.5");
    return p;
}

// .mrow .gl svg { filter: drop-shadow(0 0 3px var(--k)) } (:153)
inline constexpr GlowRecipe kGlyphRecipe { { { { 3.0f, 1.2f, 1.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } } }, 1 };
// g.shadowColor = C; g.shadowBlur = 5 with 'lighter' on a line of 1 px (:1367)
inline constexpr GlowRecipe kStemRecipe { { { { 5.0f, 1.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } } }, 1 };

const juce::Colour kHairline { 0xff1c1c1c };
const juce::Colour kMutedInk { 0xff3a3a3a };
const juce::Colour kEmptyInk { 0xff2a2a2a };
} // namespace

MixPanel::MixPanel (UiContext& c) : UiPart (c)
{
    ctx.animator.addOnFrame (this);
    subs += ctx.onSnapshot.connect ([this] { repaint(); });
    subs += ctx.onHit.connect ([this] (int lane, float gain)
    {
        if (lane < 0 || lane >= kRows || motionReduced())
            return;
        pulse_[static_cast<std::size_t> (lane)] = { true, ctx.animator.nowMs(), std::clamp (gain, 0.0f, 1.0f) };
        ctx.animator.want (this, true);
        repaint (glyphRect (lane).expanded (10.0f).toNearestInt());
    });
}

MixPanel::~MixPanel()
{
    ctx.animator.want (this, false);
    ctx.animator.removeOnFrame (this);
}

bool MixPanel::handleKey (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey && dragging_)   // the drag of a level is taken back
    {
        endDrag (true);
        return true;
    }
    return false;
}

juce::Rectangle<int> MixPanel::zone() const noexcept
{
    return getLocalBounds();
}

bool MixPanel::hitTest (int x, int y)
{
    return zone().contains (x, y);
}

// ---- geometry and values -------------------------------------------------------------------------------------------

juce::Rectangle<float> MixPanel::rowRect (int lane) noexcept
{
    return { 0.0f, static_cast<float> (kTop + lane * kRowH), 372.0f, static_cast<float> (kRowH) };
}

juce::Rectangle<float> MixPanel::glyphRect (int lane) noexcept
{
    return { static_cast<float> (kGlyphX), rowRect (lane).getY() + kGlyphY, static_cast<float> (kGlyphW), static_cast<float> (kGlyphH) };
}

juce::Rectangle<float> MixPanel::stemRect (int lane) noexcept
{
    return { static_cast<float> (kStemX), rowRect (lane).getY() + kStemY, static_cast<float> (kStemW), static_cast<float> (kStemH) };
}

juce::Rectangle<float> MixPanel::dbRect (int lane) noexcept
{
    // The page's span is only 11 px high; the whole cell takes the drag here (a hand does not aim at 11 px).
    return { static_cast<float> (kDbX), rowRect (lane).getY() + 1.0f, static_cast<float> (kDbW), static_cast<float> (kRowH - 1) };
}

juce::Rectangle<float> MixPanel::lockRect (int lane) noexcept
{
    return { static_cast<float> (kLockX), rowRect (lane).getY() + kLockY, static_cast<float> (kLockW), static_cast<float> (kLockH) };
}

MixPanel::Spot MixPanel::spotAt (juce::Point<float> p) noexcept
{
    if (p.y < static_cast<float> (kTop))
        return {};
    const int lane = static_cast<int> (std::floor ((p.y - static_cast<float> (kTop)) / static_cast<float> (kRowH)));
    if (lane < 0 || lane >= kRows)
        return {};
    if (glyphRect (lane).contains (p))
        return { lane, Part::glyph };
    if (stemRect (lane).contains (p))
        return { lane, Part::stem };
    if (dbRect (lane).contains (p))
        return { lane, Part::db };
    if (lockRect (lane).contains (p))
        return { lane, Part::lock };
    return {};
}

double MixPanel::dragDb (double v0, double dx, double dy, bool shift) noexcept
{
    const double d = (dx - dy) * (shift ? 0.02 : 0.1);
    return tt::jsRound (std::clamp (v0 + d, kDbMin, kDbMax) * 10.0) / 10.0;
}

double MixPanel::waveDragDb (double v0, double dy, bool shift) noexcept
{
    const double d = -dy * static_cast<double> (shift ? kWaveFineDbPerPx : kWaveDbPerPx);
    return tt::jsRound (std::clamp (v0 + d, kDbMin, kDbMax) * 10.0) / 10.0;
}

float MixPanel::handleY (double db, float peak) noexcept
{
    const double m = std::min (1.0, static_cast<double> (std::clamp (peak, 0.0f, 1.0f)) * std::pow (10.0, db / 20.0) * 0.8);   // as paintStem
    return 20.0f - static_cast<float> (m) * 17.0f;
}

juce::String MixPanel::dbText (double db)
{
    char buf[40];
    std::snprintf (buf, sizeof buf, "%.1f", db == 0.0 ? 0.0 : db);
    return juce::String (db > 0.0 ? "+" : "") + juce::String (buf) + " dB";
}

juce::String MixPanel::paramsText (const tt::Snd& sn)
{
    juce::StringArray parts;
    if (sn.pitch != 0.0)
        parts.add (juce::String (sn.pitch > 0.0 ? "+" : "") + jsNumber (sn.pitch) + " st");
    if (sn.decay < 0.98)
        parts.add ("decay " + pct (sn.decay));
    if (std::abs (sn.tone) > 0.05)
        parts.add (sn.tone < 0.0 ? "dark" : "bright");
    if (sn.space > 0.0)
        parts.add ("space " + pct (sn.space));
    return parts.joinIntoString (juce::String::fromUTF8 (" \xC2\xB7 "));
}

juce::String MixPanel::peakText (const UiSnapshot& s)
{
    if (s.main == nullptr)
        return {};
    char buf[40];
    std::snprintf (buf, sizeof buf, "%.1f dB", 20.0 * std::log10 (std::max (1e-6, s.main->peak)));
    return buf;
}

double MixPanel::glyphScale (int lane) const noexcept
{
    if (lane < 0 || lane >= kRows)
        return 1.0;
    const Pulse& p = pulse_[static_cast<std::size_t> (lane)];
    if (! p.active)
        return 1.0;
    const float t = std::clamp (static_cast<float> ((ctx.animator.nowMs() - p.start) / kHitMs), 0.0f, 1.0f);
    return 1.0 + 0.4 * static_cast<double> (p.gain) * static_cast<double> (1.0f - cubicBezierEase (0.2f, 0.8f, 0.3f, 1.0f, t));
}

bool MixPanel::showsHandle (int lane) const noexcept
{
    if (dragging_ || (pressLeft_ && press_.part == Part::stem))
        return press_.part == Part::stem && press_.lane == lane;
    return hover_.part == Part::stem && hover_.lane == lane;
}

double MixPanel::shownDb (int lane) const noexcept
{
    if (dragging_ && press_.lane == lane)
        return dragValue_;
    return ctx.snap().S.lanes[static_cast<std::size_t> (lane)].db;
}

// ---- the glyph pulse ---------------------------------------------------------------------------------------------------

void MixPanel::onFrame (double now)
{
    bool any = false;
    for (int l = 0; l < kRows; ++l)
    {
        Pulse& p = pulse_[static_cast<std::size_t> (l)];
        if (! p.active)
            continue;
        if (now - p.start >= kHitMs)
            p.active = false;
        else
            any = true;
        repaint (glyphRect (l).expanded (10.0f).toNearestInt());
    }
    if (! any)
        ctx.animator.want (this, false);
}

// ---- the mouse ---------------------------------------------------------------------------------------------------------

juce::String MixPanel::getTooltip()
{
    switch (spotAt (getMouseXYRelative().toFloat()).part)
    {
        case Part::glyph: return "click: mute";
        case Part::db:    return juce::String::fromUTF8 ("drag: level \xC2\xB7 dbl-click: 0 dB");
        case Part::stem:  return juce::String::fromUTF8 ("drag up or down: level (Shift: fine) \xC2\xB7 dbl-click: 0 dB");
        case Part::lock:  return "lock: the dice leave this lane alone";
        case Part::none:  break;
    }
    return {};
}

void MixPanel::setHover (Spot s)
{
    if (s == hover_)
        return;
    const Spot old = hover_;
    hover_ = s;
    for (const Spot& r : { old, s })
        if (r.part == Part::lock)
            repaint (lockRect (r.lane).expanded (2.0f).toNearestInt());
        else if (r.part == Part::stem)
            repaint (stemRect (r.lane).expanded (8.0f).toNearestInt());
    setMouseCursor (s.part == Part::db || s.part == Part::stem ? juce::MouseCursor::UpDownResizeCursor
                    : s.part != Part::none ? juce::MouseCursor::PointingHandCursor
                                           : juce::MouseCursor::NormalCursor);
}

void MixPanel::mouseMove (const juce::MouseEvent& e)
{
    setHover (spotAt (e.position));
}

void MixPanel::mouseExit (const juce::MouseEvent&)
{
    setHover ({});
}

void MixPanel::postLane (int lane, LaneParam param, double value)
{
    ctx.post (cmd::SetLaneParam { lane, param, value });
}

void MixPanel::mouseDown (const juce::MouseEvent& e)
{
    press_ = {};
    dragging_ = false;
    pressLeft_ = e.mods.isLeftButtonDown();
    if (! pressLeft_)
        return;
    press_ = spotAt (e.position);
    pressPos_ = e.position;
    if (press_.part == Part::db || press_.part == Part::stem)
    {
        pressDb_ = ctx.snap().S.lanes[static_cast<std::size_t> (press_.lane)].db;
        dragValue_ = pressDb_;
    }
}

void MixPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (! pressLeft_ || (press_.part != Part::db && press_.part != Part::stem))
        return;
    const double dy = static_cast<double> (e.position.y - pressPos_.y);
    if (press_.part == Part::stem && ! dragging_ && std::abs (dy) < static_cast<double> (kWaveSlopPx))
        return;                         // a click or a double click on the wave moves nothing
    const double v = press_.part == Part::stem
                         ? waveDragDb (pressDb_, dy, e.mods.isShiftDown())
                         : dragDb (pressDb_, static_cast<double> (e.position.x - pressPos_.x), dy, e.mods.isShiftDown());
    if (! dragging_)
    {
        if (v == pressDb_)
            return;                     // nothing changed yet: no undo step for a press that did not move the level
        dragging_ = true;
        ctx.beginGesture();             // before() of the page's pointerdown, here with the first change
    }
    if (v == dragValue_)
        return;
    dragValue_ = v;
    postLane (press_.lane, LaneParam::db, v);
    repaint (dbRect (press_.lane).toNearestInt());
    repaint (stemRect (press_.lane).expanded (8.0f).toNearestInt());
}

void MixPanel::endDrag (bool cancel)
{
    if (cancel)
        ctx.cancelGesture();
    else
        ctx.endGesture();
    press_ = {};
    dragging_ = false;
    pressLeft_ = false;
    repaint();
}

void MixPanel::mouseUp (const juce::MouseEvent& e)
{
    if (! pressLeft_ && ! dragging_)
    {
        press_ = {};
        return;                         // the drag was taken back with Escape
    }
    const Spot pressed = press_;
    const bool wasDragging = dragging_;
    press_ = {};
    dragging_ = false;
    if (! pressLeft_)
        return;
    pressLeft_ = false;
    if (wasDragging)
    {
        ctx.endGesture();
        repaint();
        return;
    }
    if (pressed.part == Part::none || spotAt (e.position) != pressed)
        return;                         // a click is a press and a release on the same button
    const auto lane = static_cast<std::size_t> (pressed.lane);
    const tt::LaneState& L = ctx.snap().S.lanes[lane];
    if (pressed.part == Part::glyph)
    {
        postLane (pressed.lane, LaneParam::mute, L.mute ? 0.0 : 1.0);   // before(); L.mute = !L.mute; dirtyM() (:1338)
    }
    else if (pressed.part == Part::lock)
    {
        const bool locked = ! L.lock;
        postLane (pressed.lane, LaneParam::lock, locked ? 1.0 : 0.0);   // before(); L.lock = !L.lock; dirtyP(); msg (:1339)
        ctx.say (str (tt::kLaneNameViews[lane]) + ": " + (locked ? "locked" : "free"));
    }
}

void MixPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! e.mods.isLeftButtonDown())
        return;
    const Spot s = spotAt (e.position);
    if (s.part == Part::db || s.part == Part::stem)
        postLane (s.lane, LaneParam::db, 0.0);      // before(); L.db = 0 (:1348)
}

// ---- painting ----------------------------------------------------------------------------------------------------------

const MixPanel::Peaks& MixPanel::peaksFor (int lane, const std::shared_ptr<const tt::Stems>& stems)
{
    Peaks& p = peaks_[static_cast<std::size_t> (lane)];
    if (p.src == stems)
        return p;
    p.src = stems;
    p.mx.fill (0.0f);
    if (stems != nullptr)
    {
        const auto& d = (*stems)[static_cast<std::size_t> (lane)];
        const std::size_t n = d.size();
        for (std::size_t c = 0; c < static_cast<std::size_t> (kStemW); ++c)
        {
            float m = 0.0f;
            const std::size_t j = (c + 1) * n / static_cast<std::size_t> (kStemW);   // Math.floor ((c + 1) * N / 200)
            for (std::size_t i = c * n / static_cast<std::size_t> (kStemW); i < j; i += 3)
                m = std::max (m, std::abs (d[i]));
            p.mx[c] = m;
        }
    }
    return p;
}

void MixPanel::paintStem (juce::Graphics& g, const UiSnapshot& s, int lane)
{
    const auto ul = static_cast<std::size_t> (lane);
    const Products* V = s.current();
    if (V == nullptr)
        return;                                         // const V = cur(); if (!V) return (:1352)

    const juce::Colour C = laneColour (lane);
    const tt::LaneState& L = s.S.lanes[ul];

    g.setColour (kHairline);                            // the dashed middle line: dash 2, gap 3
    for (int x = 0; x < kStemW; x += 5)
        g.fillRect (x, 20, 2, 1);

    if (V->pools[ul].empty())
    {
        g.setColour (juce::Colour (0xff333333));
        g.setFont (mono (10.0f));
        g.drawSingleLineText ("no hits of this kind", 196, juce::roundToInt (14.0f), juce::Justification::right);
        return;
    }

    const juce::String parts = paramsText (s.S.snd[ul]);
    if (parts.isNotEmpty())
    {
        g.setColour (grey::t3);
        g.setFont (mono (9.0f));
        g.drawSingleLineText (parts, 0, juce::roundToInt (1.02f * 9.0f), juce::Justification::left);   // textBaseline 'top'
    }

    const std::shared_ptr<const tt::Stems>& stems = (s.audition != nullptr ? s.audition : s.main)->stems;
    if (stems == nullptr)
        return;
    const Peaks& pk = peaksFor (lane, stems);
    const double gn = laneGain (L), k = std::max (gn, L.mute ? 1.0 : 0.0) * 0.8;
    juce::Path lines;
    for (int c = 0; c < kStemW; ++c)
    {
        const double m = std::min (1.0, static_cast<double> (pk.mx[static_cast<std::size_t> (c)]) * k);
        if (m <= 0.0)
            continue;
        const float x = static_cast<float> (c) + 0.5f;
        lines.startNewSubPath (x, 20.0f - static_cast<float> (m) * 17.0f);
        lines.lineTo (x, 20.0f + static_cast<float> (m) * 17.0f);
    }
    if (lines.isEmpty())
        return;
    if (L.mute)
    {
        g.setColour (juce::Colour (0xff333333));
        g.strokePath (lines, juce::PathStrokeType (1.0f));
        return;
    }
    std::uint64_t gbits = 0;
    std::memcpy (&gbits, &gn, sizeof gbits);
    const std::uint64_t key = (reinterpret_cast<std::uintptr_t> (stems.get()) * 1000003ull) ^ (gbits * 31ull) ^ static_cast<std::uint64_t> (lane + 1);
    stemGlow_.draw (g, lines, C, kStemRecipe, key);
}

// The handle of the level on the wave (in the stem's coordinates): a dashed line across at the level and, 12 px in
// from the right end, a dot with an up and a down chevron, in the colour of the lane with its glow (grey when muted).
void MixPanel::paintHandle (juce::Graphics& g, const UiSnapshot& s, int lane)
{
    const auto ul = static_cast<std::size_t> (lane);
    const tt::LaneState& L = s.S.lanes[ul];
    const juce::Colour C = L.mute ? juce::Colour (0xff666666) : laneColour (lane);
    const auto& mx = peaks_[ul].mx;   // filled by paintStem just before
    const float y = handleY (shownDb (lane), *std::max_element (mx.begin(), mx.end()));

    g.setColour (C.withAlpha (0.4f));
    for (int x = 0; x < kStemW - 24; x += 6)
        g.fillRect (static_cast<float> (x), y - 0.5f, 3.0f, 1.0f);

    const float cx = static_cast<float> (kStemW) - 12.0f;
    juce::Path h;
    h.addEllipse (cx - 3.0f, y - 3.0f, 6.0f, 6.0f);
    juce::Path chev;
    chev.startNewSubPath (cx - 3.5f, y - 6.0f);
    chev.lineTo (cx, y - 9.5f);
    chev.lineTo (cx + 3.5f, y - 6.0f);
    chev.startNewSubPath (cx - 3.5f, y + 6.0f);
    chev.lineTo (cx, y + 9.5f);
    chev.lineTo (cx + 3.5f, y + 6.0f);
    juce::Path stroke;
    juce::PathStrokeType (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (stroke, chev);
    h.addPath (stroke);
    std::uint64_t ybits = 0;
    const double yd = static_cast<double> (y);
    std::memcpy (&ybits, &yd, sizeof ybits);
    handleGlow_.draw (g, h, C, kStemRecipe, (ybits * 131ull) ^ static_cast<std::uint64_t> (lane + 1) ^ (L.mute ? 0x9e3779b9ull : 0ull));
}

void MixPanel::paintRow (juce::Graphics& g, const UiSnapshot& s, int lane)
{
    const auto ul = static_cast<std::size_t> (lane);
    const tt::LaneState& L = s.S.lanes[ul];
    const bool has = s.main != nullptr && ! s.main->pools[ul].empty();
    const juce::Colour k = laneColour (lane);
    const float y = rowRect (lane).getY();

    g.setColour (kHairline);                            // border-top: 1px solid #1c1c1c
    g.fillRect (0.0f, y, 372.0f, 1.0f);

    // ---- the glyph button: the glyph, the name, the hint ----
    {
        const juce::Colour ink = ! has ? kEmptyInk : L.mute ? kMutedInk : k;
        const float cx = static_cast<float> (kGlyphX) + kGlyphW * 0.5f;
        const float gy = y + kGlyphY;
        const float scale = static_cast<float> (glyphScale (lane));
        {
            const juce::Graphics::ScopedSaveState state (g);
            g.addTransform (juce::AffineTransform::scale (scale, scale, cx, gy + kLaneGlyphH * 0.5f));
            g.addTransform (juce::AffineTransform::translation (cx - kLaneGlyphW * 0.5f, gy));
            if (! L.mute)
                glyphGlow_.draw (g, laneGlyph (lane), k, kGlyphRecipe, static_cast<std::uint64_t> (lane + 1));
            g.setColour (ink);
            g.strokePath (laneGlyph (lane), juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        const juce::String name = str (tt::kLaneNameViews[ul]);
        const float nameTop = gy + 16.0f + 4.0f;
        g.setFont (mono (10.0f));
        g.setColour (L.mute ? kMutedInk : grey::t2);
        const int nameY = juce::roundToInt (baselineIn (nameTop, 10.0f, 10.0f));
        g.drawSingleLineText (name, juce::roundToInt (cx), nameY, juce::Justification::horizontallyCentred);
        if (L.mute)                                     // text-decoration: line-through
        {
            const float w = monoWidth (name.length(), 10.0f);
            g.fillRect (cx - w * 0.5f, static_cast<float> (nameY) - 3.0f, w, 1.0f);
        }

        const juce::String hint = str (tt::kHint[ul]);
        g.setFont (mono (8.0f));
        g.setColour (L.mute || ! has ? kEmptyInk : grey::t3);
        g.drawSingleLineText (hint, juce::roundToInt (cx), juce::roundToInt (baselineIn (nameTop + 10.0f + 4.0f - 1.0f, 8.0f, 8.0f)),
                              juce::Justification::horizontallyCentred);
    }

    // ---- the stem ----
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.addTransform (juce::AffineTransform::translation (static_cast<float> (kStemX), y + kStemY));
        paintStem (g, s, lane);
        if (has && showsHandle (lane))
            paintHandle (g, s, lane);
    }

    // ---- the level ----
    g.setFont (mono (11.0f));
    g.setColour (grey::t1);
    g.drawSingleLineText (dbText (shownDb (lane)), kDbX + kDbW - 6, juce::roundToInt (baselineIn (y + 1.0f + (55.0f - 11.0f) * 0.5f, 11.0f, 11.0f)),
                          juce::Justification::right);

    // ---- the lock ----
    {
        const bool hover = hover_.part == Part::lock && hover_.lane == lane;
        g.setColour (L.lock ? grey::t1 : hover ? grey::t2 : juce::Colour (0xff333333));
        const juce::Graphics::ScopedSaveState state (g);
        g.addTransform (juce::AffineTransform::translation (static_cast<float> (kLockX) + 8.0f, y + 23.0f));
        const juce::PathStrokeType st (1.2f);
        g.strokePath (lockBody(), st);
        g.strokePath (lockShackle(), st);
    }
}

void MixPanel::paint (juce::Graphics& g)
{
    const UiSnapshot& s = ctx.snap();

    // .ph: the title 13 px in t1, the peak 11 px on the same baseline (top 14, sides 18)
    constexpr float kTitlePx = 13.0f, kValuePx = 11.0f, kPad = 18.0f, kPhTop = 14.0f;
    const float w = static_cast<float> (getWidth());
    g.setColour (grey::t1);
    g.setFont (mono (kTitlePx).withExtraKerningFactor (0.02f));
    g.drawText ("mix", juce::Rectangle<float> (kPad, kPhTop, w * 0.5f, kTitlePx), juce::Justification::centredLeft, false);

    const juce::String peak = peakText (s);
    if (peak.isNotEmpty())
    {
        const RichText runs { { "peak ", grey::t3 }, { peak, grey::t1 } };
        int chars = 0;
        for (const auto& run : runs)
            chars += run.text.length();
        const float top = kPhTop + 0.86f * (kTitlePx - kValuePx);
        float x = w - kPad - monoWidth (chars, kValuePx);
        g.setFont (mono (kValuePx));
        for (const auto& run : runs)
        {
            const float rw = monoWidth (run.text.length(), kValuePx);
            g.setColour (run.colour);
            g.drawText (run.text, juce::Rectangle<float> (x, top, rw + 2.0f, kValuePx), juce::Justification::centredLeft, false);
            x += rw;
        }
    }

    for (int l = 0; l < kRows; ++l)
        paintRow (g, s, l);
}

} // namespace tt::plugin::ui
