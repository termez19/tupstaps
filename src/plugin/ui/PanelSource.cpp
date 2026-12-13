#include "plugin/ui/PanelSource.h"

#include <algorithm>
#include <cmath>

#include "core/tables.h"
#include "plugin/ui/LaneGlyphs.h"

namespace tt::plugin::ui
{

namespace
{
const juce::String kBlurb ("anything with hits in it: a kitchen, a walk, a drum loop. it is cut where something starts and each hit gets a kind.");

juce::String utf8 (const char* s)
{
    return juce::String::fromUTF8 (s);
}

juce::String sensText (double v)
{
    return juce::String (static_cast<int> (std::floor (v * 100.0 + 0.5))) + "%";   // pct (index.html:1148)
}

double jsRoundPos (double v) noexcept { return std::floor (v + 0.5); }

float baselineIn (float top, float lineH, float px) noexcept
{
    return top + (lineH - 1.32f * px) * 0.5f + 1.02f * px;   // JetBrains Mono: ascent 1.02 em, descent 0.3 em
}

constexpr int kCols = static_cast<int> (PanelSource::kW / (kMonoAdvance * PanelSource::kBlurbPx));   // 64 chars a line

SliderRow::Spec sensSpec()
{
    SliderRow::Spec s;
    s.label = "sensitivity";
    s.min = 0.0;
    s.max = 1.0;
    s.def = 0.55;
    s.colour = panelColour (PanelId::source);   // c: '#00ffa2'
    s.format = sensText;
    return s;
}
} // namespace

PanelSource::PanelSource (UiContext& c)
    : UiPart (c),
      buttons_ ({}, { { "load", utf8 ("load a file\xE2\x80\xA6") }, { "kitchen", "demo: kitchen" }, { "junk drawer", "demo: junk drawer" } }),
      sens_ (sensSpec())
{
    setPaintingIsUnclipped (true);   // the outline of the wave lies 1 px outside it
    addAndMakeVisible (buttons_);
    addAndMakeVisible (sens_);

    buttons_.onClick = [this] (const juce::String& id)
    {
        if (id == "load")
            pickFile();
        else
            ctx.post (cmd::Demo { id.toStdString() });
    };
    sens_.onBegin = [this] { ctx.beginGesture(); };
    sens_.onChange = [this] (double v) { ctx.post (cmd::SetParam { Param::sens, v }); };   // the engine cuts again 120 ms after the last change
    sens_.onEnd = [this] { ctx.endGesture(); };

    subs += ctx.onSnapshot.connect ([this] { onSnapshotChanged(); });
    sens_.setValue (ctx.snap().S.sens);
    requestWave();
    relayout();
}

// ---- the wave -----------------------------------------------------------------------------------------------------

void PanelSource::requestWave()
{
    const UiSnapshot& s = ctx.snap();
    if (! s.hasSource)
    {
        cutKey_.reset();
        seq_ = 0;
        return;
    }
    if (s.slices == cutKey_)
        return;
    cutKey_ = s.slices;
    const std::uint64_t seq = ++seq_;
    // The columns of drawSource (index.html:1297-1300): the peak of every 2nd sample under each of the 384 columns.
    ctx.edit (Recalc::none, false, [w = wave_, seq] (tt::Session& session)
    {
        const std::vector<float>& x = session.source();
        const std::int64_t n = static_cast<std::int64_t> (x.size());
        std::vector<float> cols (static_cast<std::size_t> (kW), 0.0f);
        for (std::int64_t c = 0; c < kW; ++c)
        {
            float m = 0.0f;
            for (std::int64_t i = c * n / kW, j = (c + 1) * n / kW; i < j; i += 2)
                m = std::max (m, std::abs (x[static_cast<std::size_t> (i)]));
            cols[static_cast<std::size_t> (c)] = m;
        }
        const std::lock_guard<std::mutex> lock (w->m);
        w->cols = std::move (cols);
        w->n = static_cast<int> (n);
        w->seq = seq;
    });
}

bool PanelSource::waveReady() const
{
    const std::lock_guard<std::mutex> lock (wave_->m);
    return seq_ != 0 && wave_->seq == seq_ && wave_->n > 0;
}

int PanelSource::slicesCount() const
{
    const UiSnapshot& s = ctx.snap();
    return s.slices != nullptr ? static_cast<int> (s.slices->size()) : 0;
}

int PanelSource::classOfSlice (int i) const
{
    const UiSnapshot& s = ctx.snap();
    const auto& sl = (*s.slices)[static_cast<std::size_t> (i)];
    if (static_cast<std::size_t> (i) < s.sliceInfo.size() && s.sliceInfo[static_cast<std::size_t> (i)].cls >= 0)
        return s.sliceInfo[static_cast<std::size_t> (i)].cls;
    return sl.autoLane;   // T.classOf: the manual class when set, else the automatic one
}

juce::Rectangle<int> PanelSource::zone() const noexcept
{
    return getLocalBounds();
}

juce::Rectangle<int> PanelSource::waveRect() const noexcept
{
    return { 0, waveY_, kW, kH };
}

bool PanelSource::hitTest (int x, int y)
{
    return zone().contains (x, y);
}

int PanelSource::sliceAt (float x) const
{
    if (! ctx.snap().hasSource || ! waveReady())
        return -1;
    int n;
    {
        const std::lock_guard<std::mutex> lock (wave_->m);
        n = wave_->n;
    }
    const double smp = static_cast<double> (x) / kW * n;
    const auto& sl = *ctx.snap().slices;
    for (std::size_t i = 0; i < sl.size(); ++i)
        if (smp >= sl[i].start && smp < sl[i].end)
            return static_cast<int> (i);
    return -1;
}

// ---- the text -----------------------------------------------------------------------------------------------------

RichText PanelSource::infoText() const
{
    const UiSnapshot& s = ctx.snap();
    const juce::Colour dim = grey::t3;
    if (! s.hasSource)
        return { { "no sound yet", dim } };
    if (hov_ >= 0 && hov_ < slicesCount())
    {
        const auto& sl = (*s.slices)[static_cast<std::size_t> (hov_)];
        const int cls = classOfSlice (hov_);
        const bool yours = static_cast<std::size_t> (hov_) < s.sliceInfo.size() && s.sliceInfo[static_cast<std::size_t> (hov_)].cls >= 0;
        RichText t;
        t.push_back ({ "hit " + juce::String (hov_ + 1) + utf8 (" \xC2\xB7 "), dim });
        t.push_back ({ juce::String (tt::kLaneNameViews[static_cast<std::size_t> (cls)].data(),
                                     tt::kLaneNameViews[static_cast<std::size_t> (cls)].size()),
                       laneColour (cls) });
        t.push_back ({ (yours ? juce::String (" (yours)") : juce::String()) + utf8 (" \xC2\xB7 ")
                           + juce::String (static_cast<int> (jsRoundPos (sl.feat.dur))) + utf8 (" ms \xC2\xB7 click: hear \xC2\xB7 alt-click: change kind"),
                       dim });
        return t;
    }
    // tellCounts (:1167)
    int counts[tt::kNumLanes] = {};
    for (int i = 0; i < slicesCount(); ++i)
        ++counts[classOfSlice (i)];
    juce::String line;
    for (int l = 0; l < tt::kNumLanes; ++l)
    {
        const auto name = tt::kLaneNameViews[static_cast<std::size_t> (l)];
        line << juce::String (name.data(), name.size()) << " " << counts[l] << utf8 (" \xC2\xB7 ");
    }
    line << "alt-click: change its kind";
    return { { line, dim } };
}

std::vector<RichText> PanelSource::wrapRuns (const RichText& runs, int cols)
{
    struct Ch
    {
        juce::juce_wchar c;
        juce::Colour colour;
    };
    std::vector<Ch> flat;
    for (const auto& r : runs)
        for (const auto c : r.text)
            flat.push_back ({ c, r.colour });

    std::vector<std::vector<Ch>> lines (1);
    std::size_t i = 0;
    while (i < flat.size())
    {
        while (i < flat.size() && flat[i].c == ' ')
            ++i;
        std::size_t j = i;
        while (j < flat.size() && flat[j].c != ' ')
            ++j;
        if (j == i)
            break;
        auto& line = lines.back();
        const int len = static_cast<int> (j - i);
        if (! line.empty() && static_cast<int> (line.size()) + 1 + len > cols)
        {
            lines.emplace_back();
        }
        else if (! line.empty())
            line.push_back ({ ' ', flat[i].colour });
        auto& cur = lines.back();
        cur.insert (cur.end(), flat.begin() + static_cast<std::ptrdiff_t> (i), flat.begin() + static_cast<std::ptrdiff_t> (j));
        i = j;
    }

    std::vector<RichText> out;
    for (const auto& line : lines)
    {
        RichText t;
        for (const auto& ch : line)
        {
            if (t.empty() || t.back().colour != ch.colour)
                t.push_back ({ juce::String(), ch.colour });
            t.back().text += juce::String::charToString (ch.c);
        }
        out.push_back (std::move (t));
    }
    return out;
}

void PanelSource::relayout()
{
    const int blurbLines = std::max (1, static_cast<int> (wrapRuns ({ { kBlurb, grey::t3 } }, kCols).size()));
    const int infoLines = std::max (1, static_cast<int> (wrapRuns (infoText(), kCols).size()));
    waveY_ = static_cast<int> (kLineH) * blurbLines + kBlurbMarginBottom;
    infoY_ = waveY_ + kH + kInfoMargin;
    const int chipsY = infoY_ + static_cast<int> (kLineH) * infoLines + kInfoMarginBottom;
    buttons_.setTopLeftPosition (0, chipsY);
    sens_.setTopLeftPosition (0, chipsY + ChipRow::kHeight);
}

// ---- events -------------------------------------------------------------------------------------------------------

void PanelSource::onSnapshotChanged()
{
    requestWave();
    if (! ctx.inGesture())
        sens_.setValue (ctx.snap().S.sens);
    if (hov_ >= slicesCount())
        hov_ = -1;
    relayout();
    repaint();
}

bool PanelSource::handleKey (const juce::KeyPress&)
{
    return false;
}

void PanelSource::setHover (int i)
{
    if (i == hov_)
        return;
    hov_ = i;
    relayout();
    repaint();
}

void PanelSource::mouseMove (const juce::MouseEvent& e)
{
    const bool inside = waveRect().toFloat().contains (e.position);
    setMouseCursor (inside ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    setHover (inside ? sliceAt (e.position.x) : -1);
}

void PanelSource::mouseExit (const juce::MouseEvent&)
{
    setMouseCursor (juce::MouseCursor::NormalCursor);
    setHover (-1);
}

void PanelSource::mouseDown (const juce::MouseEvent& e)
{
    pressLeft_ = e.mods.isLeftButtonDown();
}

void PanelSource::mouseUp (const juce::MouseEvent& e)
{
    const bool left = pressLeft_;
    pressLeft_ = false;
    if (! left || ! waveRect().toFloat().contains (e.position))
        return;
    const int i = sliceAt (e.position.x);
    if (i < 0)
        return;
    if (e.mods.isAltDown())
        ctx.post (cmd::SliceFlag { i, SliceAction::kindSource });   // the next kind, the kit stays (:1178)
    else
        ctx.post (cmd::ShotSlice { i });                            // shot (s.data)
}

void PanelSource::pickFile()
{
    // The page's hidden file input (accept audio/*, video/*, :1593); the engine reads the file (cmd::LoadFile).
    chooser_ = std::make_unique<juce::FileChooser> (utf8 ("load a file\xE2\x80\xA6"), juce::File(),
                                                    "*.wav;*.wave;*.bwf;*.aif;*.aiff;*.aifc;*.mp3;*.m4a;*.m4r;*.m4b;*.aac;*.caf;*.flac;*.ogg;*.mp4;*.m4v;*.mov;*.3gp");
    juce::Component::SafePointer<PanelSource> self (this);
    chooser_->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                           [self] (const juce::FileChooser& fc)
                           {
                               const juce::File f = fc.getResult();
                               if (self != nullptr && f != juce::File())
                                   self->ctx.post (cmd::LoadFile { f.getFullPathName().toStdString() });
                           });
}

// ---- painting -----------------------------------------------------------------------------------------------------

void PanelSource::paint (juce::Graphics& g)
{
    const auto drawLines = [&g] (const std::vector<RichText>& lines, int top)
    {
        g.setFont (mono (kBlurbPx));
        for (std::size_t k = 0; k < lines.size(); ++k)
        {
            float x = 0.0f;
            const float base = baselineIn (static_cast<float> (top) + kLineH * static_cast<float> (k), kLineH, kBlurbPx);
            for (const auto& run : lines[k])
            {
                g.setColour (run.colour);
                g.drawSingleLineText (run.text, juce::roundToInt (x), juce::roundToInt (base));
                x += monoWidth (run.text.length(), kBlurbPx);
            }
        }
    };
    drawLines (wrapRuns ({ { kBlurb, grey::t3 } }, kCols), 0);
    drawLines (wrapRuns (infoText(), kCols), infoY_);

    // the canvas, with the outline of 1 px outside it (:1162)
    const juce::Graphics::ScopedSaveState state (g);
    g.addTransform (juce::AffineTransform::translation (0.0f, static_cast<float> (waveY_)));
    g.setColour (juce::Colour (0xff1c1c1c));
    g.drawRect (-1, -1, kW + 2, kH + 2, 1);

    const UiSnapshot& s = ctx.snap();
    const float W = static_cast<float> (kW), H = static_cast<float> (kH);
    if (! s.hasSource)
    {
        g.setFont (mono (11.0f));
        g.setColour (grey::t3);
        g.drawSingleLineText ("drop a sound here, or load a demo", juce::roundToInt (W / 2.0f), juce::roundToInt (H / 2.0f),
                              juce::Justification::horizontallyCentred);
        return;
    }
    if (! waveReady())
        return;

    std::vector<float> cols;
    int n;
    {
        const std::lock_guard<std::mutex> lock (wave_->m);
        cols = wave_->cols;
        n = wave_->n;
    }
    const auto& sl = *s.slices;
    const int count = static_cast<int> (sl.size());

    // the cuts: a wash of the colour of the kind over each slice
    for (int i = 0; i < count; ++i)
    {
        const float x0 = static_cast<float> (sl[static_cast<std::size_t> (i)].start) / static_cast<float> (n) * W;
        const float x1 = static_cast<float> (sl[static_cast<std::size_t> (i)].end) / static_cast<float> (n) * W;
        g.setColour (laneColour (classOfSlice (i)).withAlpha (i == hov_ ? 0.22f : 0.08f));
        g.fillRect (x0, 0.0f, std::max (1.0f, x1 - x0), H);
    }

    // the wave: a line of 1 px per column
    g.setColour (juce::Colour (0xff6a6a6a));
    for (int c = 0; c < kW; ++c)
    {
        const float half = cols[static_cast<std::size_t> (c)] * (H / 2.0f - 4.0f);
        if (half > 0.0f)
            g.fillRect (static_cast<float> (c), H / 2.0f - half, 1.0f, 2.0f * half);
    }

    // the lines of the cuts, additive with a glow of 6 px in the colour of the kind (off = a grey line)
    for (int i = 0; i < count; ++i)
    {
        const auto& s0 = sl[static_cast<std::size_t> (i)];
        const bool off = static_cast<std::size_t> (i) < s.sliceInfo.size() && s.sliceInfo[static_cast<std::size_t> (i)].off;
        const juce::Colour hue = laneColour (classOfSlice (i));
        const float a = i == hov_ ? 1.0f : 0.8f;
        const float x = static_cast<float> (jsRoundPos (static_cast<double> (s0.start) / n * W));
        const juce::Rectangle<float> bar (x, 2.0f, 1.0f, H - 4.0f);
        paintBarGlow (g, bar, hue.withAlpha (a));
        g.setColour ((off ? juce::Colour (0xff444444) : hue).withAlpha (a));
        g.fillRect (bar);
    }
}

} // namespace tt::plugin::ui
