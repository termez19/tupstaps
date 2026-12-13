#include "plugin/ui/PanelKit.h"

#include <algorithm>
#include <cmath>

#include "core/tables.h"
#include "plugin/ui/LaneGlyphs.h"
#include "plugin/ui/PanelSource.h"

namespace tt::plugin::ui
{

namespace
{
juce::String utf8 (const char* s)
{
    return juce::String::fromUTF8 (s);
}

const juce::String kBlurb = juce::String::fromUTF8 (
    "the hits of each kind, best first. bright = in the kit. click: hear \xC2\xB7 dbl-click: favourite (always in) \xC2\xB7 "
    "shift-click: skip (never) \xC2\xB7 alt-click: change kind");
constexpr const char* kNoHits = "alt-click a hit in source to move it here";

constexpr int kLaneRows = static_cast<int> (tt::kLanes);
constexpr int kCols = static_cast<int> (PanelKit::kW / (kMonoAdvance * PanelKit::kBlurbPx));   // 64 chars a line
const juce::Colour kKitColour { 0xff4aa3ff };                                                   // c: '#4aa3ff' of the slider (:1217)
const juce::Colour kRowLine { 0xff111111 };                                                     // .srow border
const juce::Colour kMiniLine { 0xff1c1c1c }, kMiniLineHover { 0xff555555 };                      // .mini outline

// One 11 / 9 / 8 px line of the name column: the top of its line box, its line height, its size.
float baselineIn (float top, float lineH, float px) noexcept
{
    return top + (lineH - 1.32f * px) * 0.5f + 1.02f * px;   // JetBrains Mono: ascent 1.02 em, descent 0.3 em
}

juce::String laneName (int lane)
{
    const auto n = tt::kLaneNameViews[static_cast<std::size_t> (lane)];
    return juce::String (n.data(), n.size());
}

juce::String hintOf (int lane)
{
    const auto n = tt::kHint[static_cast<std::size_t> (lane)];
    return juce::String (n.data(), n.size());
}

SliderRow::Spec kitSizeSpec()
{
    SliderRow::Spec s;
    s.label = "kit size";
    s.min = 3.0;
    s.max = 8.0;
    s.def = 8.0;
    s.step = 1.0;
    s.colour = kKitColour;
    s.format = [] (double v) { return juce::String (static_cast<int> (std::floor (v + 0.5))) + " hits"; };   // v + ' hits' (:1217)
    return s;
}

void drawLine (juce::Graphics& g, const juce::String& text, float px, float x, float top, float lineH, juce::Colour c)
{
    g.setFont (mono (px));
    g.setColour (c);
    g.drawSingleLineText (text, juce::roundToInt (x), juce::roundToInt (baselineIn (top, lineH, px)));
}
} // namespace

PanelKit::PanelKit (UiContext& c) : UiPart (c), kitSize_ (kitSizeSpec())
{
    addAndMakeVisible (kitSize_);
    kitSize_.onBegin = [this] { ctx.beginGesture(); };
    kitSize_.onChange = [this] (double v) { ctx.post (cmd::SetParam { Param::kitSize, v }); };   // S.kitSize = v; repickKit() (:1217)
    kitSize_.onEnd = [this] { ctx.endGesture(); };
    kitSize_.setValue (ctx.snap().S.kitSize);
    subs += ctx.onSnapshot.connect ([this] { onSnapshotChanged(); });
}

bool PanelKit::handleKey (const juce::KeyPress&)
{
    return false;
}

juce::Rectangle<int> PanelKit::zone() const noexcept
{
    return getLocalBounds();
}

bool PanelKit::hitTest (int x, int y)
{
    return zone().contains (x, y);
}

// ---- the layout ----------------------------------------------------------------------------------------------------

int PanelKit::rowsTop() const
{
    const int lines = std::max (1, static_cast<int> (PanelSource::wrapRuns ({ { kBlurb, grey::t3 } }, kCols).size()));
    return static_cast<int> (kLineH) * lines + kBlurbMarginBottom;
}

int PanelKit::contentHeight() const
{
    return rowsTop() + kRowH * kLaneRows + kSliderMarginTop + SliderRow::kHeight;
}

void PanelKit::resized()
{
    kitSize_.setBounds (0, rowsTop() + kRowH * kLaneRows + kSliderMarginTop, getWidth(), SliderRow::kHeight);
    if (getHeight() < contentHeight())
        setSize (getWidth(), contentHeight());   // the page's flow is taller than the body; the panel has the room
}

juce::Rectangle<int> PanelKit::miniRect (int lane, int k) const noexcept
{
    // the canvas is centred in the row (the 1 px border is not part of the 41 px): 6.5 rounds to 7
    return { kNameW + k * (kMiniW + kMiniGap), rowsTop() + lane * kRowH + 7, kMiniW, kMiniH };
}

// ---- what the page lists -------------------------------------------------------------------------------------------

int PanelKit::classOf (int i) const
{
    const UiSnapshot& s = ctx.snap();
    if (static_cast<std::size_t> (i) < s.sliceInfo.size() && s.sliceInfo[static_cast<std::size_t> (i)].cls >= 0)
        return s.sliceInfo[static_cast<std::size_t> (i)].cls;
    return (*s.slices)[static_cast<std::size_t> (i)].autoLane;   // T.classOf
}

std::vector<int> PanelKit::bestOfLane (int lane, int* total) const
{
    const UiSnapshot& s = ctx.snap();
    std::vector<int> all;
    for (int i = 0; i < static_cast<int> (s.slices->size()); ++i)
        if (classOf (i) == lane)
            all.push_back (i);
    const auto score = [&s] (int i)
    {
        return static_cast<std::size_t> (i) < s.sliceInfo.size() ? s.sliceInfo[static_cast<std::size_t> (i)].score : 0.0;
    };
    std::stable_sort (all.begin(), all.end(), [&score] (int a, int b) { return score (a) > score (b); });   // b2.score - a.score (:1198)
    if (total != nullptr)
        *total = static_cast<int> (all.size());
    if (static_cast<int> (all.size()) > kMaxMinis)
        all.resize (kMaxMinis);
    return all;
}

int PanelKit::pooled (int lane) const
{
    const Products* m = ctx.snap().main.get();
    return m != nullptr && lane >= 0 && lane < tt::kLanes ? static_cast<int> (m->pools[static_cast<std::size_t> (lane)].size()) : 0;
}

juce::String PanelKit::countText (int lane) const
{
    int total = 0;
    bestOfLane (lane, &total);
    return juce::String (pooled (lane)) + " of " + (total > 0 ? juce::String (total) : juce::String ("none"));
}

std::optional<PanelKit::MiniRef> PanelKit::miniAt (juce::Point<float> p) const
{
    const int px = static_cast<int> (std::floor (p.x)), py = static_cast<int> (std::floor (p.y));
    for (int l = 0; l < kLaneRows; ++l)
    {
        const auto row = bestOfLane (l);
        for (int k = 0; k < static_cast<int> (row.size()); ++k)
            if (miniRect (l, k).contains (px, py))
                return MiniRef { l, k, row[static_cast<std::size_t> (k)] };
    }
    return std::nullopt;
}

// ---- the snapshot --------------------------------------------------------------------------------------------------

void PanelKit::onSnapshotChanged()
{
    kitSize_.setValue (ctx.snap().S.kitSize);
    // the minis move when a slice changes its kind: ask again what is under the mouse
    hover_ = isMouseOver() ? miniAt (getMouseXYRelative().toFloat()) : std::nullopt;
    repaint();
}

const PanelKit::Mini& PanelKit::miniOf (int slice)
{
    const auto cut = ctx.snap().slices;
    if (cut != cutKey_)
    {
        cutKey_ = cut;
        ++cutSerial_;
        minis_.clear();
        glow_.clear();
    }
    if (minis_.size() < cut->size())
        minis_.resize (cut->size());
    auto& slot = minis_[static_cast<std::size_t> (slice)];
    if (slot != nullptr)
        return *slot;

    // drawMini (:1313): per column c the peak of the samples [floor(c N / W), floor((c + 1) N / W)), a line from H/2 - m (H/2 - 3) to H/2 + m (H/2 - 3)
    slot = std::make_unique<Mini>();
    const auto& d = (*cut)[static_cast<std::size_t> (slice)].data;
    const std::size_t N = d.size();
    const double W = kMiniW, H = kMiniH;
    for (int c = 0; c < kMiniW; ++c)
    {
        double m = 0;
        const std::size_t i0 = static_cast<std::size_t> (std::floor (c * static_cast<double> (N) / W));
        const std::size_t i1 = static_cast<std::size_t> (std::floor ((c + 1) * static_cast<double> (N) / W));
        for (std::size_t i = i0; i < i1 && i < N; ++i)
            m = std::max (m, static_cast<double> (std::abs (d[i])));
        if (m > 0)
        {
            const auto x = static_cast<float> (c + 0.5);
            slot->path.startNewSubPath (x, static_cast<float> (H / 2 - m * (H / 2 - 3)));
            slot->path.lineTo (x, static_cast<float> (H / 2 + m * (H / 2 - 3)));
            slot->any = true;
        }
    }
    return *slot;
}

// ---- painting ------------------------------------------------------------------------------------------------------

void PanelKit::paintMini (juce::Graphics& g, int slice, juce::Colour hue, bool used, bool off, bool fav, bool hovered)
{
    const Mini& m = miniOf (slice);
    const float W = kMiniW, H = kMiniH;

    // .mini { outline: 1px solid #1c1c1c } .mini:hover { outline-color: #555 }
    g.setColour (hovered ? kMiniLineHover : kMiniLine);
    g.drawRect (-1, -1, kMiniW + 2, kMiniH + 2, 1);

    if (m.any)
    {
        if (used && ! off)
        {
            // 'lighter' blend with shadowBlur 4 in the colour of the lane: the stroke and its glow
            glow_.draw (g, m.path, hue, GlowRecipe { { { { 4.0f, 1.0f, 1.0f, 0.0f }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } } }, 1 },
                        (cutSerial_ << 16) | static_cast<std::uint64_t> (slice));
        }
        else
        {
            g.setColour (off ? juce::Colour (0xff2a2a2a) : hue.withAlpha (0.35f));
            g.strokePath (m.path, juce::PathStrokeType (1.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
        }
    }
    if (off)
    {
        g.setColour (juce::Colour (0xff555555));
        g.drawLine (4.0f, H - 4.0f, W - 4.0f, 4.0f, 1.0f);
    }
    if (fav)
    {
        // a white dot at (W - 5, 5), r 2, shadowBlur 4 in white
        const juce::Point<float> c (W - 5.0f, 5.0f);
        const float halo[][2] = { { 5.0f, 0.08f }, { 4.0f, 0.12f }, { 3.0f, 0.2f } };
        for (const auto& h : halo)
        {
            g.setColour (juce::Colours::white.withAlpha (h[1]));
            g.fillEllipse (c.x - h[0], c.y - h[0], 2.0f * h[0], 2.0f * h[0]);
        }
        g.setColour (juce::Colours::white);
        g.fillEllipse (c.x - 2.0f, c.y - 2.0f, 4.0f, 4.0f);
    }
}

void PanelKit::paint (juce::Graphics& g)
{
    const UiSnapshot& s = ctx.snap();
    const auto lines = PanelSource::wrapRuns ({ { kBlurb, grey::t3 } }, kCols);
    for (std::size_t k = 0; k < lines.size(); ++k)
        for (const auto& run : lines[k])
            drawLine (g, run.text, kBlurbPx, 0.0f, kLineH * static_cast<float> (k), kLineH, run.colour);

    const Products* main = s.main.get();
    for (int l = 0; l < kLaneRows; ++l)
    {
        const int top = rowsTop() + l * kRowH;
        int total = 0;
        const auto row = bestOfLane (l, &total);

        // .srow: border-bottom 1px #111 (the row is 42 px with it)
        g.setColour (kRowLine);
        g.fillRect (0, top + kRowH - 1, getWidth(), 1);

        // the name column: the name 11 px, the hint 8 px (2 px below), "n of m" 9 px (2 px below), 32 px in 41 centred
        drawLine (g, laneName (l), 11.0f, 0.0f, static_cast<float> (top + 5), 11.0f, total > 0 ? laneColour (l) : juce::Colour (0xff333333));
        drawLine (g, hintOf (l), 8.0f, 0.0f, static_cast<float> (top + 18), 8.0f, grey::t3);
        drawLine (g, countText (l), 9.0f, 0.0f, static_cast<float> (top + 28), 9.0f, grey::t3);

        if (row.empty())
        {
            drawLine (g, kNoHits, 10.0f, static_cast<float> (kNameW), static_cast<float> (top + 14), 14.0f, grey::t3);   // .hint
            continue;
        }
        for (int k = 0; k < static_cast<int> (row.size()); ++k)
        {
            const int i = row[static_cast<std::size_t> (k)];
            const bool used = main != nullptr && std::find (main->pools[static_cast<std::size_t> (l)].begin(),
                                                           main->pools[static_cast<std::size_t> (l)].end(), i)
                                                     != main->pools[static_cast<std::size_t> (l)].end();
            const bool off = static_cast<std::size_t> (i) < s.sliceInfo.size() && s.sliceInfo[static_cast<std::size_t> (i)].off;
            const bool fav = static_cast<std::size_t> (i) < s.sliceInfo.size() && s.sliceInfo[static_cast<std::size_t> (i)].fav;
            const juce::Graphics::ScopedSaveState state (g);
            const auto r = miniRect (l, k);
            g.setOrigin (r.getPosition());
            paintMini (g, i, laneColour (l), used, off, fav, hover_ && hover_->lane == l && hover_->k == k);
        }
    }
}

// ---- the mouse -----------------------------------------------------------------------------------------------------

void PanelKit::setHover (std::optional<MiniRef> m)
{
    if (m == hover_)
        return;
    hover_ = m;
    setMouseCursor (m ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);   // .mini { cursor: pointer }
    repaint();
}

void PanelKit::mouseMove (const juce::MouseEvent& e)
{
    setHover (miniAt (e.position));
}

void PanelKit::mouseExit (const juce::MouseEvent&)
{
    setHover (std::nullopt);
}

void PanelKit::mouseDown (const juce::MouseEvent& e)
{
    pressed_.reset();
    if (e.mods.isLeftButtonDown() && ! e.mods.isPopupMenu())
        pressed_ = miniAt (e.position);
}

// A click is a press and a release on the same mini (c.addEventListener('click'), :1207).
void PanelKit::mouseUp (const juce::MouseEvent& e)
{
    const auto was = pressed_;
    pressed_.reset();
    if (! was)
        return;
    const auto now = miniAt (e.position);
    if (now && *now == *was)
        act (*was, e.mods.isShiftDown(), e.mods.isAltDown());
}

// dblclick: the favourite, unless shift or alt is down (:1211)
void PanelKit::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isShiftDown() || e.mods.isAltDown())
        return;
    const auto m = miniAt (e.position);
    if (! m)
        return;
    const int i = m->slice;
    const bool nowFav = ! (static_cast<std::size_t> (i) < ctx.snap().sliceInfo.size() && ctx.snap().sliceInfo[static_cast<std::size_t> (i)].fav);
    ctx.post (cmd::SliceFlag { i, SliceAction::fav });
    ctx.say (nowFav ? "favourite: always in the kit" : "no longer a favourite");
}

void PanelKit::act (const MiniRef& m, bool shift, bool alt)
{
    const int i = m.slice;
    if (alt)
        ctx.post (cmd::SliceFlag { i, SliceAction::kind });   // the next kind, a fresh kit (:1206)
    else if (shift)
    {
        const bool nowOff = ! (static_cast<std::size_t> (i) < ctx.snap().sliceInfo.size() && ctx.snap().sliceInfo[static_cast<std::size_t> (i)].off);
        ctx.post (cmd::SliceFlag { i, SliceAction::off });
        ctx.say (nowOff ? "skipped: never in the kit" : "not skipped");
    }
    else
        ctx.post (cmd::ShotSlice { i });
}

} // namespace tt::plugin::ui
